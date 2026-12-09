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
#include <QTimeZone>

#include <cmath>

#include "flightlog/FlightRecorder.h"

using namespace Qt::Literals::StringLiterals;


namespace {

// Text for an H-record. The text stays on one line: control characters, line
// breaks among them, become spaces, and white space at the ends is removed.
// Pilot name and callsign are free text, and a JSON import can bring in line
// breaks. In the file, a line break would end the record.
auto headerText(const QString& text) -> QString
{
    auto result = text;
    for (auto& character : result) {
        if (character.category() == QChar::Other_Control) {
            character = u' ';
        }
    }
    return result.simplified();
}

// The date of a date record, in either form: "HFDTEDDMMYY", as written until
// 2015 and by earlier versions of this app, and "HFDTEDATE:DDMMYY", which a
// flight number ",NN" may follow. Invalid if the line is not a date record,
// or if it does not hold a date.
auto dateOfDateRecord(const QByteArray& line) -> QDate
{
    if (!line.startsWith("HFDTE")) {
        return {};
    }
    auto digits = line.mid(5);
    if (digits.startsWith("DATE:")) {
        digits = digits.mid(5);
    }
    if (digits.size() < 6) {
        return {};
    }
    bool dayOk = false;
    bool monthOk = false;
    bool yearOk = false;
    const int day = digits.mid(0, 2).toInt(&dayOk);
    const int month = digits.mid(2, 2).toInt(&monthOk);
    const int year = digits.mid(4, 2).toInt(&yearOk);
    if (!dayOk || !monthOk || !yearOk) {
        return {};
    }
    return {2000 + year, month, day};
}

// True if the line is a B-record: "B", the time HHMMSS, the latitude DDMMmmm
// with N or S, the longitude DDDMMmmm with E or W, the fix validity A or V,
// and pressure altitude and GPS altitude with five characters each, of which
// the first may be a minus sign. Other recorders add more after that.
auto isBRecord(const QByteArray& line) -> bool
{
    if ((line.size() < 35) || (line.at(0) != 'B')) {
        return false;
    }
    const auto digits = [&line](qsizetype from, qsizetype count) {
        for (auto i = from; i < from + count; i++) {
            if ((line.at(i) < '0') || (line.at(i) > '9')) {
                return false;
            }
        }
        return true;
    };
    const auto altitude = [&line, &digits](qsizetype from) {
        return ((line.at(from) == '-') || digits(from, 1)) && digits(from + 1, 4);
    };
    return digits(1, 13)
        && ((line.at(14) == 'N') || (line.at(14) == 'S'))
        && digits(15, 8)
        && ((line.at(23) == 'E') || (line.at(23) == 'W'))
        && ((line.at(24) == 'A') || (line.at(24) == 'V'))
        && altitude(25)
        && altitude(30);
}

} // namespace


Flightlog::FlightRecorder::FlightRecorder(const QString& trackDirectory, QObject* parent)
    : QObject(parent)
    , m_trackDir(trackDirectory)
{
}


auto Flightlog::FlightRecorder::shouldRecord(const TrackPoint& point) const -> bool
{
    if (!point.isValid()) {
        return false;
    }

    // Record if enough time has passed
    if (!m_lastTimestamp.isValid()
        || static_cast<double>(m_lastTimestamp.secsTo(point.timestamp)) >= minTimeInterval.toS())
    {
        return true;
    }

    // Record if we've moved far enough
    if (m_lastCoordinate.isValid()
        && m_lastCoordinate.distanceTo(point.coordinate) >= minDistance.toM())
    {
        return true;
    }

    return false;
}


void Flightlog::FlightRecorder::addFix(const TrackPoint& point)
{
    if (!shouldRecord(point)) {
        return;
    }
    if (m_track.size() >= maxTrackPoints) {
        return;
    }

    m_track.append(point);
    m_geoPath.addCoordinate(point.coordinate);
    m_lastCoordinate = point.coordinate;
    m_lastTimestamp = point.timestamp;
    writeToTrackFile(point);
    emit trackGeoPathChanged();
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
    const auto stored = file.readAll();
    file.close();

    // The fixes are exported as they were recorded. A line that is not a
    // complete B-record is left out: the app may have died while it wrote
    // one, see resumeFlight().
    QDate date;
    QByteArray fixes;
    const auto lines = stored.split('\n');
    for (const auto& rawLine : lines) {
        const auto line = rawLine.trimmed();
        if (!date.isValid()) {
            date = dateOfDateRecord(line);
        }
        if (isBRecord(line)) {
            fixes.append(line);
            fixes.append("\r\n");
        }
    }
    if (fixes.isEmpty()) {
        return {};
    }

    // The header is written anew, from the flight as it is in the log now.
    // The header in the file is from the takeoff, when the flight had no
    // pilot yet, and the user may have corrected the entry since. Only the
    // date is taken from the file: the times of the fixes count from it, and
    // it stays what it was when the user moves the takeoff of the entry.
    if (!date.isValid() && flight.startTime().isValid()) {
        date = flight.startTime().toUTC().date();
    }
    return igcHeader(flight, date) + fixes;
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


auto Flightlog::FlightRecorder::igcHeader(const Flight& flight, const QDate& date) -> QByteArray
{
    // A-record: manufacturer and serial number of the recorder, three
    // characters each. "XXX" is the code of all manufacturers whose
    // recorders are not IGC-approved.
    QByteArray header("AXXXENR\r\n");

    // H-records, in the order of the IGC specification
    if (date.isValid()) {
        header.append("HFDTEDATE:" + date.toString(u"ddMMyy"_s).toLatin1() + "\r\n");
    }
    const auto pilot = headerText(flight.pilotName());
    if (!pilot.isEmpty()) {
        header.append("HFPLTPILOTINCHARGE:" + pilot.toUtf8() + "\r\n");
    }
    const auto callsign = headerText(flight.aircraftCallsign());
    if (!callsign.isEmpty()) {
        header.append("HFGIDGLIDERID:" + callsign.toUtf8() + "\r\n");
    }
    header.append("HFDTM100GPSDATUM:WGS-1984\r\n");
    header.append("HFFTYFRTYPE:Enroute Flight Navigation\r\n");

    // Datum of the GPS altitude in the B-records. The IGC format means the
    // height above the WGS84 ellipsoid. The app has the altitude above mean
    // sea level, which is the height above the geoid, for every source of
    // positions. "GEO" says so; the record is the one that the CIVL
    // specification for recorders without IGC approval gives for this.
    header.append("HFALGALTGPS:GEO\r\n");
    return header;
}


auto Flightlog::FlightRecorder::toIGC(const Flight& flight, const FlightTrack& track) -> QByteArray
{
    if (track.isEmpty()) {
        return {};
    }

    // The B-records hold the time of day only; their times count from the
    // date in the header. That date is therefore the date of the first fix,
    // and not the date of the takeoff, which is a moment earlier and can be
    // on the day before.
    QDate date;
    for (const auto& pt : track) {
        if (pt.isValid()) {
            date = pt.timestamp.toUTC().date();
            break;
        }
    }
    if (!date.isValid() && flight.startTime().isValid()) {
        date = flight.startTime().toUTC().date();
    }

    auto igc = igcHeader(flight, date);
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

    const auto utc = pt.timestamp.toUTC().time();

    // Latitude DDMMmmm and longitude DDDMMmmm: degrees, and thousandths of a
    // minute. Round the angle as a whole, and to the nearest thousandth.
    // Cutting off the fraction would move every point towards the equator
    // and the prime meridian, and rounding the minutes alone could give
    // "60000" for them.
    const auto latitude = std::llround(std::abs(pt.coordinate.latitude()) * 60000.0);
    const auto longitude = std::llround(std::abs(pt.coordinate.longitude()) * 60000.0);
    const auto latChar = (pt.coordinate.latitude() >= 0) ? 'N' : 'S';
    const auto lonChar = (pt.coordinate.longitude() >= 0) ? 'E' : 'W';

    // Fix validity: "A" for a 3D fix, "V" for a 2D fix. Without GPS
    // altitude the fix is a 2D fix, and the altitude is written as zero.
    // The pressure altitude is zero if it is not known.
    const bool hasGpsAltitude = !qIsNaN(pt.coordinate.altitude());
    const int gpsAlt = hasGpsAltitude ? static_cast<int>(std::round(pt.coordinate.altitude())) : 0;
    const int pressAlt = std::isfinite(pt.pressureAltitude) ? static_cast<int>(std::round(pt.pressureAltitude)) : 0;

    // B-record: BHHMMSSDDMMmmmNDDDMMmmmEAPPPPPGGGGG. A negative altitude has
    // its sign in the place of the first digit.
    return QStringLiteral("B%1%2%3%4%5%6%7%8%9%10%11%12\r\n")
        .arg(utc.hour(), 2, 10, QChar(u'0'))
        .arg(utc.minute(), 2, 10, QChar(u'0'))
        .arg(utc.second(), 2, 10, QChar(u'0'))
        .arg(latitude / 60000, 2, 10, QChar(u'0'))
        .arg(latitude % 60000, 5, 10, QChar(u'0'))
        .arg(QLatin1Char(latChar))
        .arg(longitude / 60000, 3, 10, QChar(u'0'))
        .arg(longitude % 60000, 5, 10, QChar(u'0'))
        .arg(QLatin1Char(lonChar))
        .arg(QLatin1Char(hasGpsAltitude ? 'A' : 'V'))
        .arg(pressAlt, 5, 10, QChar(u'0'))
        .arg(gpsAlt, 5, 10, QChar(u'0'))
        .toUtf8();
}


auto Flightlog::FlightRecorder::trackFromIGC(const QByteArray& igcData, const QDate& date) -> FlightTrack
{
    FlightTrack track;

    // The date of the first fix, as the file gives it
    QDate fileDate;

    // The B-records hold the time of day only. To know the day of a fix,
    // count the midnights passed since the first fix.
    int daysSinceFirstFix = 0;
    QTime previousTime;

    const auto lines = igcData.split('\n');
    for (const auto& rawLine : lines) {
        const auto line = rawLine.trimmed();

        if (!fileDate.isValid()) {
            fileDate = dateOfDateRecord(line);
        }
        if (!isBRecord(line)) {
            continue;
        }

        // Time: HHMMSS
        const QTime time(line.mid(1, 2).toInt(), line.mid(3, 2).toInt(), line.mid(5, 2).toInt());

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
        if (time.isValid()) {
            // A time of day that is more than twelve hours before the one
            // of the last fix is on the next day. A smaller step back is
            // not a new day: position sources do not always deliver their
            // fixes in order.
            if (previousTime.isValid() && (previousTime.secsTo(time) < -12 * 60 * 60)) {
                daysSinceFirstFix++;
            }
            previousTime = time;

            // The date of the file comes first. The given date is the
            // takeoff date of the log entry, which the user can edit.
            const auto dateOfFirstFix = fileDate.isValid() ? fileDate : date;
            if (dateOfFirstFix.isValid()) {
                pt.timestamp = QDateTime(dateOfFirstFix.addDays(daysSinceFirstFix), time, QTimeZone::UTC);
            }
        }

        if (pt.coordinate.isValid()) {
            track.append(pt);
        }
    }

    return track;
}
