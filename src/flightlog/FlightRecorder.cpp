/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
 *   stefan.kebekus@gmail.com                                              *
 *                                                                         *
 *   This program is free software; you can redistribute it and/or modify  *
 *   it under the terms of the GNU General Public License as published by  *
 *   the Free Software Foundation; either version 3 of the License, or     *
 *   (at your option) any later version.                                   *
 *                                                                         *
 *   This program is distributed in the hope that it will be useful,       *
 *   but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 *   MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 *   GNU General Public License for more details.                          *
 *                                                                         *
 *   You should have received a copy of the GNU General Public License     *
 *   along with this program; if not, write to the                         *
 *   Free Software Foundation, Inc.,                                       *
 *   59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.             *
 ***************************************************************************/

#include <QDir>
#include <QFile>
#include <QGeoPath>
#include <QSaveFile>

#include "flightlog/FlightRecorder.h"

using namespace Qt::Literals::StringLiterals;


Flightlog::FlightRecorder::FlightRecorder(QObject* parent)
    : QObject(parent)
{
}


auto Flightlog::FlightRecorder::makeTrackPoint(const Positioning::PositionInfo& info, Units::Distance pressureAltitude) -> TrackPoint
{
    TrackPoint pt;
    auto coord = info.coordinate();
    auto gpsAlt = info.trueAltitudeAMSL();
    if (gpsAlt.isFinite()) {
        coord.setAltitude(gpsAlt.toM());
    }
    pt.coordinate = coord;
    pt.timestamp = info.timestamp();
    if (pressureAltitude.isFinite()) {
        pt.pressureAltitude = pressureAltitude.toM();
    }
    return pt;
}


auto Flightlog::FlightRecorder::shouldRecord(const Positioning::PositionInfo& info) const -> bool
{
    if (!info.isValid()) {
        return false;
    }

    // Record if enough time has passed
    if (!m_lastTimestamp.isValid()
        || static_cast<double>(m_lastTimestamp.secsTo(info.timestamp())) >= minTimeInterval.toS())
    {
        return true;
    }

    // Record if we've moved far enough
    if (m_lastCoordinate.isValid()
        && m_lastCoordinate.distanceTo(info.coordinate()) >= minDistance.toM())
    {
        return true;
    }

    return false;
}


void Flightlog::FlightRecorder::recordFiltered(const Positioning::PositionInfo& info, Units::Distance pressureAltitude)
{
    if (!shouldRecord(info)) {
        return;
    }
    if (m_track.size() >= maxTrackPoints) {
        return;
    }

    const auto point = makeTrackPoint(info, pressureAltitude);
    m_track.append(point);
    m_geoPath.addCoordinate(info.coordinate());
    m_lastCoordinate = info.coordinate();
    m_lastTimestamp = info.timestamp();
    writeToTrackFile(point);
    emit trackGeoPathChanged();
}


void Flightlog::FlightRecorder::processPositionUpdate(FlightDetector::DetectionState state,
                                                       const Positioning::PositionInfo& info,
                                                       Units::Distance pressureAltitude)
{
    // Handle state transitions
    if (state != m_previousState) {
        if (state == FlightDetector::TakeoffPhase) {
            // New detection cycle — clear everything
            closeTrackFile();
            m_lastCoordinate = {};
            m_lastTimestamp = {};
            m_track.clear();
            m_geoPath = {};
            emit trackGeoPathChanged();
        } else if (m_previousState == FlightDetector::LandingPhase) {
            // Landing or touch-and-go — reset for next recording.
            // Track saving is handled by FlightLog::onLandingDetected.
            m_lastCoordinate = {};
            m_lastTimestamp = {};
        }
        m_previousState = state;
    }

    // Record based on current state
    if (state == FlightDetector::TakeoffPhase
        || state == FlightDetector::InFlight
        || state == FlightDetector::LandingPhase) {
        recordFiltered(info, pressureAltitude);
    }
}


void Flightlog::FlightRecorder::beginFlight(const Flight& flight)
{
    closeTrackFile();
    m_flight = flight;
    m_flightInProgress = true;

    // The takeoff phase has usually recorded points already. If not, the
    // file is started with the first point, see writeToTrackFile().
    if (!m_track.isEmpty()) {
        startTrackFile();
    }
}


void Flightlog::FlightRecorder::resumeFlight(const Flight& flight)
{
    clearTrack();
    m_flight = flight;
    m_flightInProgress = true;
    if (flight.trackFile().isEmpty()) {
        return;
    }

    // Read what has been recorded before the app ended. If the file cannot
    // be read, a new file is started with the first point.
    m_trackFile.setFileName(m_trackDir + u"/"_s + flight.trackFile());
    if (!m_trackFile.open(QIODevice::ReadOnly)) {
        return;
    }
    const auto igcData = m_trackFile.readAll();
    m_trackFile.close();

    auto date = flight.startTime().isValid() ? flight.startTime().toUTC().date() : QDate();
    m_track = trackFromIGC(igcData, date);
    for (const auto& pt : std::as_const(m_track)) {
        m_geoPath.addCoordinate(pt.coordinate);
    }
    if (!m_track.isEmpty()) {
        m_lastCoordinate = m_track.constLast().coordinate;
        m_lastTimestamp = m_track.constLast().timestamp;
    }

    // Go on at the end of the file. The app may have ended in the middle of
    // a line.
    m_trackFileName = flight.trackFile();
    if (!m_trackFile.open(QIODevice::WriteOnly | QIODevice::Append)) {
        m_trackFileFailed = true;
    } else if (!igcData.isEmpty() && !igcData.endsWith('\n')) {
        if ((m_trackFile.write("\r\n") != 2) || !m_trackFile.flush()) {
            m_trackFileFailed = true;
            m_trackFile.close();
        }
    }
    emit trackGeoPathChanged();
}


void Flightlog::FlightRecorder::closeTrackFile()
{
    if (m_trackFile.isOpen()) {
        m_trackFile.close();
    }
    m_trackFileName.clear();
    m_trackFileFailed = false;
    m_flightInProgress = false;
    m_flight = {};
}


void Flightlog::FlightRecorder::startTrackFile()
{
    const QDir dir;
    if (!dir.mkpath(m_trackDir)) {
        m_trackFileFailed = true;
        return;
    }

    const auto name = trackFileName(m_flight);
    const auto igcData = toIGC(m_flight, m_track);
    m_trackFile.setFileName(m_trackDir + u"/"_s + name);
    if (!m_trackFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        m_trackFileFailed = true;
        return;
    }
    if ((m_trackFile.write(igcData) != igcData.size()) || !m_trackFile.flush()) {
        m_trackFileFailed = true;
        m_trackFile.close();
        m_trackFile.remove();
        return;
    }
    m_trackFileName = name;
    emit trackFileStarted(name);
}


void Flightlog::FlightRecorder::writeToTrackFile(const TrackPoint& point)
{
    if (!m_flightInProgress || m_trackFileFailed) {
        return;
    }
    if (!m_trackFile.isOpen()) {
        // Writes the whole track, which includes the point
        startTrackFile();
        return;
    }

    // Flush after every point: what has been handed to the operating system
    // survives the death of this process.
    const auto record = bRecord(point);
    if ((m_trackFile.write(record) != record.size()) || !m_trackFile.flush()) {
        // Keep what is in the file. saveTrack() writes the file anew.
        m_trackFileFailed = true;
        m_trackFile.close();
    }
}


void Flightlog::FlightRecorder::clearTrack()
{
    closeTrackFile();
    m_track.clear();
    m_track.squeeze();
    m_geoPath = {};
    m_previousState = FlightDetector::Idle;
    m_lastCoordinate = {};
    m_lastTimestamp = {};
    emit trackGeoPathChanged();
}


auto Flightlog::FlightRecorder::trackGeoPath() const -> QGeoPath
{
    return m_geoPath;
}


bool Flightlog::FlightRecorder::saveTrack(Flight& flight)
{
    if (m_track.isEmpty()) {
        return true;
    }

    // The usual case: the track is in its file already, see
    // writeToTrackFile()
    if (m_trackFile.isOpen() && !m_trackFileFailed) {
        m_trackFile.close();
        flight.setTrackFile(m_trackFileName);
        return true;
    }

    // Otherwise write the whole track. This replaces an incomplete file only
    // if all of it can be written.

    // Ensure tracks directory exists
    const QDir dir;
    if (!dir.mkpath(m_trackDir)) {
        return false;
    }

    const auto name = trackFileName(flight);
    auto igcData = toIGC(flight, m_track);
    QSaveFile file(m_trackDir + u"/"_s + name);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (file.write(igcData) != igcData.size()) {
        file.cancelWriting();
        return false;
    }
    if (!file.commit()) {
        return false;
    }
    flight.setTrackFile(name);
    return true;
}


auto Flightlog::FlightRecorder::trackFileName(const Flight& flight) -> QString
{
    // Generate filename from start time (seconds precision avoids collisions for
    // back-to-back legs whose start times fall within the same minute)
    auto dateTimeStr = flight.startTime().isValid()
        ? flight.startTime().toUTC().toString(u"yyyyMMdd_HHmmss"_s)
        : QDateTime::currentDateTimeUtc().toString(u"yyyyMMdd_HHmmss"_s);
    return u"track_%1.igc"_s.arg(dateTimeStr);
}


auto Flightlog::FlightRecorder::loadTrackPath(const Flight& flight) const -> QList<QGeoCoordinate>
{
    if (flight.trackFile().isEmpty()) {
        return {};
    }

    QFile file(m_trackDir + u"/"_s + flight.trackFile());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }

    auto igcData = file.readAll();
    file.close();

    auto date = flight.startTime().isValid() ? flight.startTime().toUTC().date() : QDate();
    auto trackPoints = trackFromIGC(igcData, date);

    QList<QGeoCoordinate> path;
    path.reserve(trackPoints.size());
    for (const auto& pt : std::as_const(trackPoints)) {
        path.append(pt.coordinate);
    }
    return path;
}


auto Flightlog::FlightRecorder::exportToIGC(const Flight& flight) const -> QByteArray
{
    if (flight.trackFile().isEmpty()) {
        return {};
    }

    QFile file(m_trackDir + u"/"_s + flight.trackFile());
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}


auto Flightlog::FlightRecorder::trackFileExists(const Flight& flight) const -> bool
{
    return !flight.trackFile().isEmpty() && QFile::exists(m_trackDir + u"/"_s + flight.trackFile());
}


void Flightlog::FlightRecorder::removeTrack(Flight& flight)
{
    if (flight.trackFile().isEmpty()) {
        return;
    }

    QFile::remove(m_trackDir + u"/"_s + flight.trackFile());
    flight.setTrackFile({});
}


auto Flightlog::FlightRecorder::toIGC(const Flight& flight, const FlightTrack& track) -> QByteArray
{
    if (track.isEmpty()) {
        return {};
    }

    QByteArray igc;

    // A-record: manufacturer and flight recorder ID
    igc.append("AXXENROUTE\r\n");

    // H-records: header information
    if (flight.startTime().isValid()) {
        auto utc = flight.startTime().toUTC();
        igc.append(QStringLiteral("HFDTE%1%2%3\r\n")
            .arg(utc.date().day(), 2, 10, QChar(u'0'))
            .arg(utc.date().month(), 2, 10, QChar(u'0'))
            .arg(utc.date().year() % 100, 2, 10, QChar(u'0'))
            .toUtf8());
    }

    if (!flight.pilotName().isEmpty()) {
        igc.append(QStringLiteral("HFPLTPILOTINCHARGE:%1\r\n").arg(flight.pilotName()).toUtf8());
    }
    if (!flight.aircraftCallsign().isEmpty()) {
        igc.append(QStringLiteral("HFGIDGLIDERID:%1\r\n").arg(flight.aircraftCallsign()).toUtf8());
    }
    igc.append("HFFTYFRTYPE:Enroute Flight Navigation\r\n");

    // B-records: track fixes
    for (const auto& pt : track) {
        igc.append(bRecord(pt));
    }

    return igc;
}


auto Flightlog::FlightRecorder::bRecord(const TrackPoint& pt) -> QByteArray
{
    if (!pt.isValid()) {
        return {};
    }

    auto utc = pt.timestamp.toUTC().time();
    auto lat = pt.coordinate.latitude();
    auto lon = pt.coordinate.longitude();

    // Latitude: DDMMmmmN/S
    auto latChar = lat >= 0 ? 'N' : 'S';
    lat = std::abs(lat);
    const int latDeg = static_cast<int>(lat);
    const int latMin = static_cast<int>((lat - latDeg) * 60000);

    // Longitude: DDDMMmmmE/W
    auto lonChar = lon >= 0 ? 'E' : 'W';
    lon = std::abs(lon);
    const int lonDeg = static_cast<int>(lon);
    const int lonMin = static_cast<int>((lon - lonDeg) * 60000);

    // Pressure altitude and GPS altitude from coordinate
    const int gpsAlt = !qIsNaN(pt.coordinate.altitude()) ? static_cast<int>(std::round(pt.coordinate.altitude())) : 0;
    const int pressAlt = std::isfinite(pt.pressureAltitude) ? static_cast<int>(std::round(pt.pressureAltitude)) : 0;

    // B-record: BHHMMSSDDMMmmmNDDDMMmmmEAPPPPPGGGGG
    return QStringLiteral("B%1%2%3%4%5%6%7%8%9A%10%11\r\n")
        .arg(utc.hour(), 2, 10, QChar(u'0'))
        .arg(utc.minute(), 2, 10, QChar(u'0'))
        .arg(utc.second(), 2, 10, QChar(u'0'))
        .arg(latDeg, 2, 10, QChar(u'0'))
        .arg(latMin, 5, 10, QChar(u'0'))
        .arg(QLatin1Char(latChar))
        .arg(lonDeg, 3, 10, QChar(u'0'))
        .arg(lonMin, 5, 10, QChar(u'0'))
        .arg(QLatin1Char(lonChar))
        .arg(pressAlt, 5, 10, QChar(u'0'))
        .arg(gpsAlt, 5, 10, QChar(u'0'))
        .toUtf8();
}


auto Flightlog::FlightRecorder::trackFromIGC(const QByteArray& igcData, const QDate& date) -> FlightTrack
{
    FlightTrack track;

    // Parse H-record date if no date provided
    QDate flightDate = date;

    const auto lines = igcData.split('\n');
    for (const auto& rawLine : lines) {
        auto line = rawLine.trimmed();

        // Parse HFDTE date record: HFDTEddmmyy
        if (!flightDate.isValid() && line.startsWith("HFDTE") && line.size() >= 11) {
            int dayStart = 5;
            // Skip optional "DATE:" or ":"
            if (line.size() >= 15 && line.mid(5, 5) == "DATE:") {
                dayStart = 10;
            }
            if (line.size() >= dayStart + 6) {
                const int dd = line.mid(dayStart, 2).toInt();
                const int mm = line.mid(dayStart + 2, 2).toInt();
                const int yy = line.mid(dayStart + 4, 2).toInt();
                flightDate = QDate(2000 + yy, mm, dd);
            }
        }

        // Parse B-record: BHHMMSSDDMMmmmNDDDMMmmmEAPPPPPGGGGG
        // Minimum length: 1 + 6 + 8 + 9 + 1 + 5 + 5 = 35
        if (line.size() < 35 || line[0] != 'B') {
            continue;
        }

        const int hh = line.mid(1, 2).toInt();
        const int mm = line.mid(3, 2).toInt();
        const int ss = line.mid(5, 2).toInt();

        // Latitude: DDMMmmmN/S
        const int latDeg = line.mid(7, 2).toInt();
        const int latMin = line.mid(9, 5).toInt(); // in thousandths of minutes
        const char latHem = line[14];
        double lat = latDeg + latMin / 60000.0;
        if (latHem == 'S') {
            lat = -lat;
        }

        // Longitude: DDDMMmmmE/W
        const int lonDeg = line.mid(15, 3).toInt();
        const int lonMin = line.mid(18, 5).toInt();
        const char lonHem = line[23];
        double lon = lonDeg + lonMin / 60000.0;
        if (lonHem == 'W') {
            lon = -lon;
        }

        // Validity flag at position 24: 'A' = 3D fix (GPS altitude valid), 'V' = 2D fix
        // Pressure altitude at 25-29, GPS altitude at 30-34
        const char validity = line[24];
        const int pressAlt = line.mid(25, 5).toInt();
        const int gpsAlt = line.mid(30, 5).toInt();

        TrackPoint pt;
        if (validity == 'A') {
            pt.coordinate = QGeoCoordinate(lat, lon, gpsAlt);
        } else {
            pt.coordinate = QGeoCoordinate(lat, lon);
        }
        if (pressAlt != 0) {
            pt.pressureAltitude = pressAlt;
        }
        if (flightDate.isValid()) {
            pt.timestamp = QDateTime(flightDate, QTime(hh, mm, ss), QTimeZone::UTC);
        }

        if (pt.coordinate.isValid()) {
            track.append(pt);
        }
    }

    return track;
}
