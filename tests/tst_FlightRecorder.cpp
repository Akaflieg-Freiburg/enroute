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
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <cmath>
#include <limits>

#include "flightlog/FlightRecorder.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;
using Flightlog::FlightRecorder;
using Flightlog::FlightTrack;
using Flightlog::TrackPoint;

/* Tests for the IGC files of FlightRecorder
 *
 * The recorder writes the track of a flight to an IGC file, reads tracks from
 * IGC files, and hands out the IGC file of a flight for export. These tests
 * cover the content of the files. The interplay of the recorder with the
 * flight detector is covered by tst_FlightSession.
 */

namespace {

constexpr auto unknown = std::numeric_limits<double>::quiet_NaN();

// Time of day on 1 June 2026, UTC
auto at(int hours, int minutes, int seconds) -> QDateTime
{
    return {QDate(2026, 6, 1), QTime(hours, minutes, seconds), QTimeZone::UTC};
}

// Latitude or longitude from degrees and thousandths of a minute, the unit of
// the IGC format. The degrees give the sign.
auto angle(int degrees, int thousandthsOfMinutes) -> double
{
    const auto value = std::abs(degrees) + (thousandthsOfMinutes / 60000.0);
    return (degrees < 0) ? -value : value;
}

// A track point. Without altitude, the coordinate is two-dimensional.
auto point(const QDateTime& time, double latitude, double longitude, double altitude = unknown, double pressureAltitude = unknown) -> TrackPoint
{
    TrackPoint pt;
    pt.coordinate = std::isnan(altitude) ? QGeoCoordinate(latitude, longitude) : QGeoCoordinate(latitude, longitude, altitude);
    pt.pressureAltitude = pressureAltitude;
    pt.timestamp = time;
    return pt;
}

// Points near Freiburg airfield (EDTF), 400 m and 15 s apart, so that the
// recorder keeps each of them. 'count' points, the first at 'start'.
auto trackFrom(const QDateTime& start, int count) -> FlightTrack
{
    const QGeoCoordinate edtf(angle(48, 1362), angle(7, 49962), 245.0);
    FlightTrack track;
    for (int i = 0; i < count; i++) {
        auto coordinate = edtf.atDistanceAndAzimuth(400.0 * i, 0.0);
        coordinate.setAltitude(245.0 + (20.0 * i));
        TrackPoint pt;
        pt.coordinate = coordinate;
        pt.pressureAltitude = 250.0 + (20.0 * i);
        pt.timestamp = start.addSecs(15LL * i);
        track.append(pt);
    }
    return track;
}

// A flight that takes off at the given time
auto flightAt(const QDateTime& start) -> Flight
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setStartTime(start);
    flight.setAircraftCallsign(u"D-EULL"_s);
    return flight;
}

// The lines of IGC content, without line ends and without empty lines
auto lines(const QByteArray& igc) -> QList<QByteArray>
{
    QList<QByteArray> result;
    for (const auto& line : igc.split('\n')) {
        if (!line.trimmed().isEmpty()) {
            result.append(line.trimmed());
        }
    }
    return result;
}

// The B-records of IGC content, without line ends
auto bRecords(const QByteArray& igc) -> QList<QByteArray>
{
    QList<QByteArray> result;
    for (const auto& line : lines(igc)) {
        if (line.startsWith('B')) {
            result.append(line);
        }
    }
    return result;
}

// The first line of IGC content that starts with the given text, without
// line end. Empty if there is none.
auto lineStartingWith(const QByteArray& igc, const QByteArray& start) -> QByteArray
{
    for (const auto& line : lines(igc)) {
        if (line.startsWith(start)) {
            return line;
        }
    }
    return {};
}

// One thousandth of a minute, in degrees: the resolution of the IGC format
constexpr auto resolution = 1.0 / 60000.0;

// An IGC file as an earlier version of the app wrote it: an A-record that
// reads as manufacturer "XXE", the short form of the date line, and a fix
// without GPS altitude that is flagged as a 3D fix.
const QByteArray fileOfEarlierVersion =
    "AXXENROUTE\r\n"
    "HFDTE010626\r\n"
    "HFGIDGLIDERID:D-EULL\r\n"
    "HFFTYFRTYPE:Enroute Flight Navigation\r\n"
    "B1000104801362N00749962EA0025000245\r\n"
    "B1000254801578N00749962EA0027000265\r\n"
    "B1000404801794N00749962EA0000000000\r\n";

// A directory with a recorder in it, and what a test needs to look at the
// track files
struct Recording
{
    Recording()
        : recorder(dir.path() + u"/tracks"_s)
    {
        QObject::connect(&recorder, &FlightRecorder::trackFileStarted, &recorder,
                         [this](const QString& name) { startedTrackFile = name; });
    }

    // Path of a track file
    [[nodiscard]] auto path(const QString& name) const -> QString { return dir.path() + u"/tracks/"_s + name; }

    // Content of a track file; empty if it cannot be read
    [[nodiscard]] auto content(const QString& name) const -> QByteArray
    {
        QFile file(path(name));
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return file.readAll();
    }

    // Write a track file, as if an earlier run of the app had recorded it
    void write(const QString& name, const QByteArray& igc) const
    {
        QVERIFY(QDir().mkpath(dir.path() + u"/tracks"_s));
        QFile file(path(name));
        QVERIFY(file.open(QIODevice::WriteOnly));
        QCOMPARE(file.write(igc), igc.size());
    }

    // Record a complete flight: the first point in the takeoff phase, the
    // others after the takeoff is confirmed. Returns the flight as it is in
    // the log after the landing.
    auto record(Flight flight, const FlightTrack& track) -> Flight
    {
        recorder.addFix(track.constFirst());
        recorder.beginFlight(flight);
        for (const auto& pt : track.sliced(1)) {
            recorder.addFix(pt);
        }
        const auto saved = recorder.saveTrack(flight);
        recorder.clearTrack();
        return saved ? flight : Flight();
    }

    QTemporaryDir dir;
    FlightRecorder recorder;

    // Argument of the last trackFileStarted()
    QString startedTrackFile;
};

} // namespace


class tst_FlightRecorder : public QObject
{
    Q_OBJECT

private slots:
    // Writing: the header
    void fileWithOnePoint();
    void aRecordNamesAManufacturerWithoutIgcApproval();
    void headerWithoutPilotAndCallsign();
    void dateOfTheHeaderIsTheDateOfTheFirstFix();
    void headerTextStaysOnOneLine();
    void headerTextKeepsLettersOutsideAscii();
    void headerNamesTheDatumOfTheGpsAltitude();
    void noFileForAnEmptyTrack();

    // Writing: the B-records
    void bRecordFormat();
    void hemispheres();
    void coordinatesAreRounded();
    void roundingCarriesIntoTheDegrees();
    void polesAndDateLine();
    void timesAreWrittenInUtc();
    void negativeAltitudes();
    void fixWithoutGpsAltitudeIsFlaggedAs2D();
    void fixAtAltitudeZeroIsA3DFix();
    void pointWithoutTimeIsLeftOut();

    // Reading
    void roundTrip();
    void roundTripOfManyPoints();
    void readsBothFormsOfTheDateLine_data();
    void readsBothFormsOfTheDateLine();
    void dateOfTheFileComesBeforeTheGivenDate();
    void givenDateIsUsedIfTheFileHasNone();
    void withoutAnyDateThePointsHaveNoTime();
    void invalidDateLineIsIgnored();
    void readsFileOfEarlierVersion();
    void readsUnixLineEnds();
    void linesThatAreNotFixesAreIgnored();
    void bRecordWithExtensionIsRead();

    // Midnight UTC
    void trackOverMidnight();
    void trackOverMidnightIsReadFromFileOfEarlierVersion();
    void smallStepBackInTimeIsNotMidnight();

    // The track file on disk
    void trackFileGrowsWithTheTrack();
    void resumedTrackOverMidnightGoesOnWhereItEnded();

    // Export
    void exportHasTheHeaderOfTheLogEntry();
    void exportKeepsTheFixes();
    void exportKeepsTheDateOfTheTrack();
    void exportDoesNotChangeTheTrackFile();
    void exportOfFileOfEarlierVersion();
    void exportLeavesOutIncompleteLines();
    void exportWithoutTrackIsEmpty();
};


//
// Writing: the header
//

void tst_FlightRecorder::fileWithOnePoint()
{
    auto flight = flightAt(at(10, 0, 0));
    flight.setPilotName(u"Test Pilot"_s);
    const auto igc = FlightRecorder::toIGC(flight, {point(at(10, 0, 10), angle(48, 1362), angle(7, 49962), 245.0, 250.0)});

    // The order of the H-records is the order of the IGC specification
    QCOMPARE(igc, QByteArray("AXXXENR\r\n"
                             "HFDTEDATE:010626\r\n"
                             "HFPLTPILOTINCHARGE:Test Pilot\r\n"
                             "HFGIDGLIDERID:D-EULL\r\n"
                             "HFDTM100GPSDATUM:WGS-1984\r\n"
                             "HFFTYFRTYPE:Enroute Flight Navigation\r\n"
                             "HFALGALTGPS:GEO\r\n"
                             "B1000104801362N00749962EA0025000245\r\n"));
}


void tst_FlightRecorder::aRecordNamesAManufacturerWithoutIgcApproval()
{
    // "A", the manufacturer code "XXX" for recorders without IGC approval,
    // and a serial number of three characters
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), trackFrom(at(10, 0, 10), 2));
    QCOMPARE(lines(igc).constFirst(), QByteArray("AXXXENR"));
}


void tst_FlightRecorder::headerWithoutPilotAndCallsign()
{
    Flight flight;
    flight.setStartTime(at(10, 0, 0));
    flight.setPilotName(u"   "_s);
    const auto igc = FlightRecorder::toIGC(flight, trackFrom(at(10, 0, 10), 2));

    QVERIFY(lineStartingWith(igc, "HFPLT").isEmpty());
    QVERIFY(lineStartingWith(igc, "HFGID").isEmpty());
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));
    QCOMPARE(bRecords(igc).size(), 2);
}


void tst_FlightRecorder::dateOfTheHeaderIsTheDateOfTheFirstFix()
{
    // The takeoff is one second before midnight, the first recorded fix is
    // after it. The times of the B-records count from the date in the
    // header, so that date is the date of the first fix.
    const auto igc = FlightRecorder::toIGC(flightAt(at(23, 59, 59)), trackFrom(at(0, 0, 5).addDays(1), 2));
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:020626"));

    // A flight without takeoff time
    const auto withoutTime = FlightRecorder::toIGC(Flight(), trackFrom(at(10, 0, 10), 2));
    QCOMPARE(lineStartingWith(withoutTime, "HFDTE"), QByteArray("HFDTEDATE:010626"));
}


void tst_FlightRecorder::headerTextStaysOnOneLine()
{
    // A line break can come in through a JSON import. In the file it would
    // end the H-record, and what follows would be read as a record of its own.
    auto flight = flightAt(at(10, 0, 0));
    flight.setPilotName(u"Test\r\nB1000104801362N00749962EA0025000245\tPilot"_s);
    flight.setAircraftCallsign(u"D-EULL\nHFDTEDATE:010199"_s);
    const auto igc = FlightRecorder::toIGC(flight, trackFrom(at(10, 0, 10), 2));

    QCOMPARE(lineStartingWith(igc, "HFPLT"), QByteArray("HFPLTPILOTINCHARGE:Test B1000104801362N00749962EA0025000245 Pilot"));
    QCOMPARE(lineStartingWith(igc, "HFGID"), QByteArray("HFGIDGLIDERID:D-EULL HFDTEDATE:010199"));
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));
    QCOMPARE(bRecords(igc).size(), 2);
    QCOMPARE(lines(igc).size(), 9);
}


void tst_FlightRecorder::headerTextKeepsLettersOutsideAscii()
{
    auto flight = flightAt(at(10, 0, 0));
    flight.setPilotName(u"Jürgen Müller"_s);
    const auto igc = FlightRecorder::toIGC(flight, trackFrom(at(10, 0, 10), 2));
    QCOMPARE(lineStartingWith(igc, "HFPLT"), u"HFPLTPILOTINCHARGE:Jürgen Müller"_s.toUtf8());
}


void tst_FlightRecorder::headerNamesTheDatumOfTheGpsAltitude()
{
    // The app records the altitude above mean sea level, which is the height
    // above the geoid, for every source of positions. The IGC format means
    // the height above the WGS84 ellipsoid unless the file says "GEO".
    const QByteArray record = "HFALGALTGPS:GEO";

    // In a file as the recorder writes it during the flight
    const auto track = trackFrom(at(10, 0, 10), 3);
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track);
    QCOMPARE(lines(igc).count(record), 1);

    // The record comes after the other H-records and before the fixes
    QCOMPARE(lines(igc).indexOf(record), lines(igc).indexOf(bRecords(igc).constFirst()) - 1);

    // The altitudes are written as they are given, and read back unchanged
    QVERIFY(bRecords(igc).constFirst().endsWith("00245"));
    QCOMPARE(FlightRecorder::trackFromIGC(igc).constFirst().coordinate.altitude(), 245.0);

    // In an export, also of a file from an earlier version of the app, which
    // did not have the record. Its altitudes are above mean sea level, too.
    Recording r;
    auto flight = r.record(flightAt(at(10, 0, 0)), track);
    QCOMPARE(lines(r.recorder.exportToIGC(flight)).count(record), 1);

    QVERIFY(!fileOfEarlierVersion.contains(record));
    r.write(flight.trackFile(), fileOfEarlierVersion);
    QCOMPARE(lines(r.recorder.exportToIGC(flight)).count(record), 1);
}


void tst_FlightRecorder::noFileForAnEmptyTrack()
{
    QVERIFY(FlightRecorder::toIGC(flightAt(at(10, 0, 0)), {}).isEmpty());
}


//
// Writing: the B-records
//

void tst_FlightRecorder::bRecordFormat()
{
    // B, time HHMMSS, latitude DDMMmmmN, longitude DDDMMmmmE, fix validity,
    // pressure altitude and GPS altitude with five digits each
    const auto igc = FlightRecorder::toIGC(flightAt(at(9, 5, 0)), {point(at(9, 5, 7), angle(8, 5), angle(7, 49962), 1234.4, 1300.6)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B0905070800005N00749962EA0130101234"});
}


void tst_FlightRecorder::hemispheres()
{
    const FlightTrack track {
        point(at(10, 0, 0), angle(48, 1362), angle(7, 49962), 100.0),
        point(at(10, 0, 15), angle(-33, 56780), angle(151, 10620), 100.0),
        point(at(10, 0, 30), angle(-34, 49320), angle(-58, 32160), 100.0),
        point(at(10, 0, 45), angle(40, 38400), angle(-73, 46740), 100.0),
    };
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track);
    QCOMPARE(bRecords(igc), (QList<QByteArray> {
                                "B1000004801362N00749962EA0000000100",
                                "B1000153356780S15110620EA0000000100",
                                "B1000303449320S05832160WA0000000100",
                                "B1000454038400N07346740WA0000000100",
                            }));

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        QVERIFY(std::abs(read.at(i).coordinate.latitude() - track.at(i).coordinate.latitude()) < 1e-9);
        QVERIFY(std::abs(read.at(i).coordinate.longitude() - track.at(i).coordinate.longitude()) < 1e-9);
    }
}


void tst_FlightRecorder::coordinatesAreRounded()
{
    // 1362.6 and 49962.4 thousandths of a minute. Cutting off the fraction
    // would move every track towards the equator and the prime meridian.
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)),
                                           {point(at(10, 0, 10), 48.0 + (1362.6 / 60000.0), 7.0 + (49962.4 / 60000.0), 245.0)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B1000104801363N00749962EA0000000245"});

    // No point is further from its record than half the resolution
    const auto track = trackFrom(at(10, 0, 10), 40);
    const auto read = FlightRecorder::trackFromIGC(FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track));
    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        QVERIFY(std::abs(read.at(i).coordinate.latitude() - track.at(i).coordinate.latitude()) <= (0.5 * resolution) + 1e-12);
        QVERIFY(std::abs(read.at(i).coordinate.longitude() - track.at(i).coordinate.longitude()) <= (0.5 * resolution) + 1e-12);
    }
}


void tst_FlightRecorder::roundingCarriesIntoTheDegrees()
{
    // 59.9996 minutes are 60.000 minutes when rounded, which is one degree
    // more and no minutes: never "60000" in the minutes
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)),
                                           {point(at(10, 0, 10), 47.0 + (59999.6 / 60000.0), -(7.0 + (59999.6 / 60000.0)), 245.0)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B1000104800000N00800000WA0000000245"});
}


void tst_FlightRecorder::polesAndDateLine()
{
    const FlightTrack track {
        point(at(10, 0, 0), 90.0, 180.0, 100.0),
        point(at(10, 0, 15), -90.0, -180.0, 100.0),
        point(at(10, 0, 30), 0.0, 0.0, 100.0),
        // Rounds to the pole and to the date line
        point(at(10, 0, 45), 89.999999, 179.999999, 100.0),
        // South of the equator and west of the prime meridian by less than
        // the resolution
        point(at(10, 1, 0), -0.000001, -0.000001, 100.0),
    };
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track);
    QCOMPARE(bRecords(igc), (QList<QByteArray> {
                                "B1000009000000N18000000EA0000000100",
                                "B1000159000000S18000000WA0000000100",
                                "B1000300000000N00000000EA0000000100",
                                "B1000459000000N18000000EA0000000100",
                                "B1001000000000S00000000WA0000000100",
                            }));

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), track.size());
    QCOMPARE(read.at(0).coordinate, QGeoCoordinate(90.0, 180.0, 100.0));
    QCOMPARE(read.at(1).coordinate, QGeoCoordinate(-90.0, -180.0, 100.0));
    QCOMPARE(read.at(2).coordinate, QGeoCoordinate(0.0, 0.0, 100.0));
    QCOMPARE(read.at(3).coordinate, QGeoCoordinate(90.0, 180.0, 100.0));
    QCOMPARE(read.at(4).coordinate, QGeoCoordinate(0.0, 0.0, 100.0));
}


void tst_FlightRecorder::timesAreWrittenInUtc()
{
    // 01:30:10 on 2 June in a time zone two hours ahead of UTC is 23:30:10
    // on 1 June. Fractions of a second are cut off.
    const QDateTime local(QDate(2026, 6, 2), QTime(1, 30, 10, 900), QTimeZone::fromSecondsAheadOfUtc(2 * 60 * 60));
    auto flight = flightAt(local.addSecs(-10));
    const auto igc = FlightRecorder::toIGC(flight, {point(local, angle(48, 1362), angle(7, 49962), 245.0)});

    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B2330104801362N00749962EA0000000245"});

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).timestamp, at(23, 30, 10));
    QCOMPARE(read.at(0).timestamp.timeSpec(), Qt::UTC);
}


void tst_FlightRecorder::negativeAltitudes()
{
    // The sign takes the place of the first digit. The pressure altitude is
    // below zero at any airfield near sea level when the pressure is high.
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), {point(at(10, 0, 10), angle(52, 18480), angle(4, 45840), -5.4, -139.0)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B1000105218480N00445840EA-0139-0005"});

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).coordinate.altitude(), -5.0);
    QCOMPARE(read.at(0).pressureAltitude, -139.0);
}


void tst_FlightRecorder::fixWithoutGpsAltitudeIsFlaggedAs2D()
{
    // "V" is a 2D fix, and its GPS altitude is written as zero. "A" would
    // claim that the aircraft was at sea level.
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), {point(at(10, 0, 10), angle(48, 1362), angle(7, 49962), unknown, 250.0)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B1000104801362N00749962EV0025000000"});

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).coordinate.type(), QGeoCoordinate::Coordinate2D);
    QCOMPARE(read.at(0).pressureAltitude, 250.0);
}


void tst_FlightRecorder::fixAtAltitudeZeroIsA3DFix()
{
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), {point(at(10, 0, 10), angle(48, 1362), angle(7, 49962), 0.0)});
    QCOMPARE(bRecords(igc), QList<QByteArray> {"B1000104801362N00749962EA0000000000"});

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).coordinate.type(), QGeoCoordinate::Coordinate3D);
    QCOMPARE(read.at(0).coordinate.altitude(), 0.0);

    // No pressure altitude: the field is zero, and reads as "unknown"
    QVERIFY(std::isnan(read.at(0).pressureAltitude));
}


void tst_FlightRecorder::pointWithoutTimeIsLeftOut()
{
    auto track = trackFrom(at(10, 0, 10), 3);
    track[0].timestamp = {};
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track);

    QCOMPARE(bRecords(igc).size(), 2);
    QVERIFY(bRecords(igc).constFirst().startsWith("B100025"));
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));
}


//
// Reading
//

void tst_FlightRecorder::roundTrip()
{
    const auto track = trackFrom(at(10, 0, 10), 25);
    const auto read = FlightRecorder::trackFromIGC(FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track));

    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        QCOMPARE(read.at(i).timestamp, track.at(i).timestamp);
        QVERIFY(read.at(i).coordinate.distanceTo(track.at(i).coordinate) < 1.5);
        QCOMPARE(read.at(i).coordinate.altitude(), std::round(track.at(i).coordinate.altitude()));
        QCOMPARE(read.at(i).pressureAltitude, std::round(track.at(i).pressureAltitude));
    }

    // What has been read is written as it was read
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), read);
    QCOMPARE(igc, FlightRecorder::toIGC(flightAt(at(10, 0, 0)), track));
    QCOMPARE(FlightRecorder::toIGC(flightAt(at(10, 0, 0)), FlightRecorder::trackFromIGC(igc)), igc);
}


void tst_FlightRecorder::roundTripOfManyPoints()
{
    // Points all over the globe, with altitudes above and below zero, some
    // of them without GPS altitude or without pressure altitude. The points
    // are 15 s apart, so the track passes midnight UTC more than once.
    QRandomGenerator random(20261209);
    FlightTrack track;
    for (int i = 0; i < 20000; i++) {
        const auto latitude = random.bounded(180.0) - 90.0;
        const auto longitude = random.bounded(360.0) - 180.0;
        const auto altitude = ((i % 7) == 0) ? unknown : random.bounded(10000.0) - 500.0;
        const auto pressureAltitude = ((i % 5) == 0) ? unknown : random.bounded(10000.0) - 500.0;
        track.append(point(at(20, 0, 0).addSecs(15LL * i), latitude, longitude, altitude, pressureAltitude));
    }
    QVERIFY(track.constFirst().timestamp.daysTo(track.constLast().timestamp) >= 3);

    const auto igc = FlightRecorder::toIGC(flightAt(at(20, 0, 0)), track);

    // Every B-record has the fixed format
    static const QRegularExpression format(u"^B[0-2][0-9][0-5][0-9][0-5][0-9][0-9]{7}[NS][01][0-9]{7}[EW][AV][-0-9][0-9]{4}[-0-9][0-9]{4}$"_s);
    const auto records = bRecords(igc);
    QCOMPARE(records.size(), track.size());
    for (const auto& record : records) {
        QVERIFY2(format.match(QString::fromLatin1(record)).hasMatch(), record.constData());
        // Minutes are below 60
        QVERIFY2(record.mid(9, 5).toInt() < 60000, record.constData());
        QVERIFY2(record.mid(18, 5).toInt() < 60000, record.constData());
    }

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        const auto& original = track.at(i);
        const auto& copy = read.at(i);
        QCOMPARE(copy.timestamp, original.timestamp);
        QVERIFY(std::abs(copy.coordinate.latitude() - original.coordinate.latitude()) <= (0.5 * resolution) + 1e-9);
        QVERIFY(std::abs(copy.coordinate.longitude() - original.coordinate.longitude()) <= (0.5 * resolution) + 1e-9);
        if (std::isnan(original.coordinate.altitude())) {
            QCOMPARE(copy.coordinate.type(), QGeoCoordinate::Coordinate2D);
        } else {
            QCOMPARE(copy.coordinate.altitude(), std::round(original.coordinate.altitude()));
        }
        // A pressure altitude of zero cannot be told from an unknown one
        if (std::isnan(original.pressureAltitude) || (std::round(original.pressureAltitude) == 0.0)) {
            QVERIFY(std::isnan(copy.pressureAltitude));
        } else {
            QCOMPARE(copy.pressureAltitude, std::round(original.pressureAltitude));
        }
    }

    // Writing what has been read gives the same file
    QCOMPARE(FlightRecorder::toIGC(flightAt(at(20, 0, 0)), read), igc);
}


void tst_FlightRecorder::readsBothFormsOfTheDateLine_data()
{
    QTest::addColumn<QByteArray>("dateLine");

    QTest::newRow("short form, until 2015") << QByteArray("HFDTE010626");
    QTest::newRow("long form") << QByteArray("HFDTEDATE:010626");
    QTest::newRow("long form with flight number") << QByteArray("HFDTEDATE:010626,01");
}


void tst_FlightRecorder::readsBothFormsOfTheDateLine()
{
    QFETCH(QByteArray, dateLine);

    const auto read = FlightRecorder::trackFromIGC("AXXXENR\r\n" + dateLine + "\r\nB1000104801362N00749962EA0025000245\r\n");
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
}


void tst_FlightRecorder::dateOfTheFileComesBeforeTheGivenDate()
{
    // The given date is the takeoff date of the log entry, which the user
    // can edit. The file knows when its fixes were taken.
    const auto igc = FlightRecorder::toIGC(flightAt(at(10, 0, 0)), trackFrom(at(10, 0, 10), 2));
    const auto read = FlightRecorder::trackFromIGC(igc, QDate(2025, 1, 1));
    QCOMPARE(read.size(), 2);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
    QCOMPARE(read.at(1).timestamp, at(10, 0, 25));
}


void tst_FlightRecorder::givenDateIsUsedIfTheFileHasNone()
{
    const auto read = FlightRecorder::trackFromIGC("AXXXENR\r\nB1000104801362N00749962EA0025000245\r\n", QDate(2026, 6, 1));
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
}


void tst_FlightRecorder::withoutAnyDateThePointsHaveNoTime()
{
    // The positions are still good for the map
    const auto read = FlightRecorder::trackFromIGC("AXXXENR\r\nB1000104801362N00749962EA0025000245\r\n");
    QCOMPARE(read.size(), 1);
    QVERIFY(!read.at(0).timestamp.isValid());
    QVERIFY(read.at(0).coordinate.isValid());
}


void tst_FlightRecorder::invalidDateLineIsIgnored()
{
    const QByteArray igc = "AXXXENR\r\nHFDTEDATE:321399\r\nB1000104801362N00749962EA0025000245\r\n";

    const auto read = FlightRecorder::trackFromIGC(igc, QDate(2026, 6, 1));
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));

    QVERIFY(!FlightRecorder::trackFromIGC(igc).at(0).timestamp.isValid());
}


void tst_FlightRecorder::readsFileOfEarlierVersion()
{
    const auto read = FlightRecorder::trackFromIGC(fileOfEarlierVersion);

    QCOMPARE(read.size(), 3);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
    QCOMPARE(read.at(2).timestamp, at(10, 0, 40));
    QVERIFY(std::abs(read.at(0).coordinate.latitude() - angle(48, 1362)) < 1e-9);
    QVERIFY(std::abs(read.at(0).coordinate.longitude() - angle(7, 49962)) < 1e-9);
    QCOMPARE(read.at(0).coordinate.altitude(), 245.0);
    QCOMPARE(read.at(0).pressureAltitude, 250.0);
}


void tst_FlightRecorder::readsUnixLineEnds()
{
    auto igc = fileOfEarlierVersion;
    igc.replace("\r\n", "\n");
    QCOMPARE(FlightRecorder::trackFromIGC(igc).size(), 3);
}


void tst_FlightRecorder::linesThatAreNotFixesAreIgnored()
{
    // A B-record that is cut off, as the app leaves it when it dies while it
    // writes; an empty line; records of other types; a position that does
    // not exist
    const QByteArray igc = "AXXXENR\r\n"
                           "HFDTEDATE:010626\r\n"
                           "B1000104801362N00749962EA0025000245\r\n"
                           "B10002548015\r\n"
                           "\r\n"
                           "LXXX a comment that is as long as a B-record\r\n"
                           "B1000409901794N00749962EA0027000265\r\n"
                           "B1000554801794N00749962EA0027000265\r\n"
                           "GSECURITYRECORD\r\n";
    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 2);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
    QCOMPARE(read.at(1).timestamp, at(10, 0, 55));

    // Lines that start with "B" and are long enough, but do not have the
    // format of a B-record. Read as numbers, their fields would be zero: a
    // point in the Gulf of Guinea.
    for (const QByteArray line : {
             "BXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXXX",
             "B10001048 1362N00749962EA0025000245",
             "B1000104801362X00749962EA0025000245",
             "B1000104801362N00749962XA0025000245",
             "B1000104801362N00749962EX0025000245",
             "B1000104801362N00749962EA00250+0245",
             "B1000104801362N00749962EA002500024X",
         }) {
        QVERIFY2(FlightRecorder::trackFromIGC("HFDTEDATE:010626\r\n" + line + "\r\n").isEmpty(), line.constData());
    }
}


void tst_FlightRecorder::bRecordWithExtensionIsRead()
{
    // Other recorders add fields after the GPS altitude, such as the fix
    // accuracy. The app does not write them, and reads past them.
    const auto read = FlightRecorder::trackFromIGC("HFDTEDATE:010626\r\nB1000104801362N00749962EA0025000245012\r\n");
    QCOMPARE(read.size(), 1);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 10));
    QCOMPARE(read.at(0).coordinate.altitude(), 245.0);
}


//
// Midnight UTC
//

void tst_FlightRecorder::trackOverMidnight()
{
    // Six points, 15 s apart; the third is the last one before midnight
    const auto track = trackFrom(at(23, 59, 20), 6);
    QCOMPARE(track.at(2).timestamp, at(23, 59, 50));
    QCOMPARE(track.at(3).timestamp.date(), QDate(2026, 6, 2));

    const auto igc = FlightRecorder::toIGC(flightAt(at(23, 59, 10)), track);
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));
    QVERIFY(bRecords(igc).at(2).startsWith("B235950"));
    QVERIFY(bRecords(igc).at(3).startsWith("B000005"));

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        QCOMPARE(read.at(i).timestamp, track.at(i).timestamp);
    }
}


void tst_FlightRecorder::trackOverMidnightIsReadFromFileOfEarlierVersion()
{
    // The short date line, and the date handed in by the caller
    const QByteArray fixes = "B2359504801362N00749962EA0025000245\r\n"
                             "B0000054801578N00749962EA0027000265\r\n"
                             "B0000204801794N00749962EA0029000285\r\n";

    for (const auto& read : {FlightRecorder::trackFromIGC("AXXENROUTE\r\nHFDTE010626\r\n" + fixes),
                             FlightRecorder::trackFromIGC("AXXENROUTE\r\n" + fixes, QDate(2026, 6, 1))}) {
        QCOMPARE(read.size(), 3);
        QCOMPARE(read.at(0).timestamp, at(23, 59, 50));
        QCOMPARE(read.at(1).timestamp, at(0, 0, 5).addDays(1));
        QCOMPARE(read.at(2).timestamp, at(0, 0, 20).addDays(1));
    }
}


void tst_FlightRecorder::smallStepBackInTimeIsNotMidnight()
{
    // Position sources do not always deliver their fixes in order. Only a
    // step back of more than twelve hours is a new day.
    const QByteArray igc = "AXXXENR\r\n"
                           "HFDTEDATE:010626\r\n"
                           "B1000204801362N00749962EA0025000245\r\n"
                           "B1000154801578N00749962EA0027000265\r\n"
                           "B1000304801794N00749962EA0029000285\r\n";
    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), 3);
    QCOMPARE(read.at(0).timestamp, at(10, 0, 20));
    QCOMPARE(read.at(1).timestamp, at(10, 0, 15));
    QCOMPARE(read.at(2).timestamp, at(10, 0, 30));
}


//
// The track file on disk
//

void tst_FlightRecorder::trackFileGrowsWithTheTrack()
{
    Recording r;
    const auto track = trackFrom(at(10, 0, 10), 4);
    auto flight = flightAt(at(10, 0, 0));

    // Takeoff phase: nothing on disk
    r.recorder.addFix(track.at(0));
    QVERIFY(r.startedTrackFile.isEmpty());

    // Takeoff confirmed: the file holds what has been recorded
    r.recorder.beginFlight(flight);
    QCOMPARE(r.startedTrackFile, u"track_20260601_100000.igc"_s);
    QCOMPARE(r.content(r.startedTrackFile), FlightRecorder::toIGC(flight, track.first(1)));

    // Every point is in the file as soon as it is recorded, and the file is
    // at all times what toIGC() gives for the track so far
    for (qsizetype i = 1; i < track.size(); i++) {
        r.recorder.addFix(track.at(i));
        QCOMPARE(r.content(r.startedTrackFile), FlightRecorder::toIGC(flight, track.first(i + 1)));
    }

    // A fix that the recorder does not keep is not written
    r.recorder.addFix(point(track.constLast().timestamp.addSecs(2), track.constLast().coordinate.latitude(), track.constLast().coordinate.longitude(), 300.0));
    QCOMPARE(bRecords(r.content(r.startedTrackFile)).size(), 4);

    QVERIFY(r.recorder.saveTrack(flight));
    QCOMPARE(flight.trackFile(), r.startedTrackFile);
    QCOMPARE(r.content(flight.trackFile()), FlightRecorder::toIGC(flight, track));
}


void tst_FlightRecorder::resumedTrackOverMidnightGoesOnWhereItEnded()
{
    // The app dies after midnight, in a flight that started before it
    Recording r;
    const auto track = trackFrom(at(23, 59, 20), 6);
    auto flight = flightAt(at(23, 59, 10));
    {
        Recording died;
        died.recorder.addFix(track.at(0));
        died.recorder.beginFlight(flight);
        for (const auto& pt : track.sliced(1)) {
            died.recorder.addFix(pt);
        }
        flight.setTrackFile(died.startedTrackFile);
        r.write(flight.trackFile(), died.content(flight.trackFile()));
    }

    r.recorder.resumeFlight(flight);
    QCOMPARE(r.recorder.trackGeoPath().size(), 6);

    // The last point of the file is from 00:00:35 on 2 June. A fix at the
    // same place three seconds later is too close to it, in distance and in
    // time, and is not kept.
    const auto last = track.constLast();
    QCOMPARE(last.timestamp, at(0, 0, 35).addDays(1));
    r.recorder.addFix(point(last.timestamp.addSecs(3), last.coordinate.latitude(), last.coordinate.longitude(), 300.0));
    QCOMPARE(r.recorder.trackGeoPath().size(), 6);
    QCOMPARE(bRecords(r.content(flight.trackFile())).size(), 6);

    // A fix twelve seconds later is kept, and goes to the end of the file
    r.recorder.addFix(point(last.timestamp.addSecs(12), last.coordinate.latitude(), last.coordinate.longitude(), 300.0));
    QCOMPARE(r.recorder.trackGeoPath().size(), 7);
    QVERIFY(r.recorder.saveTrack(flight));

    const auto read = FlightRecorder::trackFromIGC(r.content(flight.trackFile()));
    QCOMPARE(read.size(), 7);
    QCOMPARE(read.at(0).timestamp, at(23, 59, 20));
    QCOMPARE(read.at(6).timestamp, at(0, 0, 47).addDays(1));
}


//
// Export
//

void tst_FlightRecorder::exportHasTheHeaderOfTheLogEntry()
{
    // The track file is written during the flight, when the log entry has
    // neither a pilot nor any correction by the user
    Recording r;
    auto flight = r.record(flightAt(at(10, 0, 0)), trackFrom(at(10, 0, 10), 5));
    QVERIFY(!flight.trackFile().isEmpty());
    QVERIFY(lineStartingWith(r.content(flight.trackFile()), "HFPLT").isEmpty());

    // After the flight, the user completes the entry
    flight.setPilotName(u"Test Pilot"_s);
    flight.setAircraftCallsign(u"D-KEBE"_s);
    const auto igc = r.recorder.exportToIGC(flight);

    QCOMPARE(lines(igc).first(7), (QList<QByteArray> {
                                      "AXXXENR",
                                      "HFDTEDATE:010626",
                                      "HFPLTPILOTINCHARGE:Test Pilot",
                                      "HFGIDGLIDERID:D-KEBE",
                                      "HFDTM100GPSDATUM:WGS-1984",
                                      "HFFTYFRTYPE:Enroute Flight Navigation",
                                      "HFALGALTGPS:GEO",
                                  }));
    QCOMPARE(lines(igc).size(), 12);

    // Every line ends with CR LF
    QCOMPARE(igc.count("\r\n"), 12);
    QCOMPARE(igc.count('\n'), 12);
    QVERIFY(igc.endsWith("\r\n"));

    // The user removes the callsign again
    flight.setAircraftCallsign({});
    QVERIFY(lineStartingWith(r.recorder.exportToIGC(flight), "HFGID").isEmpty());
}


void tst_FlightRecorder::exportKeepsTheFixes()
{
    Recording r;
    const auto track = trackFrom(at(10, 0, 10), 5);
    auto flight = r.record(flightAt(at(10, 0, 0)), track);
    flight.setPilotName(u"Test Pilot"_s);

    const auto igc = r.recorder.exportToIGC(flight);
    QCOMPARE(bRecords(igc), bRecords(r.content(flight.trackFile())));
    QCOMPARE(bRecords(igc), bRecords(FlightRecorder::toIGC(flight, track)));

    // The export is the file that the recorder would write for the entry
    QCOMPARE(igc, FlightRecorder::toIGC(flight, track));
}


void tst_FlightRecorder::exportKeepsTheDateOfTheTrack()
{
    // The user moves the takeoff of the entry to another day and time. The
    // fixes were taken when they were taken: the date of the export must
    // fit the times of its B-records.
    Recording r;
    const auto track = trackFrom(at(23, 59, 20), 6);
    auto flight = r.record(flightAt(at(23, 59, 10)), track);
    flight.setStartTime(QDateTime(QDate(2026, 6, 15), QTime(8, 0, 0), QTimeZone::UTC));

    const auto igc = r.recorder.exportToIGC(flight);
    QCOMPARE(lineStartingWith(igc, "HFDTE"), QByteArray("HFDTEDATE:010626"));

    const auto read = FlightRecorder::trackFromIGC(igc);
    QCOMPARE(read.size(), track.size());
    for (qsizetype i = 0; i < track.size(); i++) {
        QCOMPARE(read.at(i).timestamp, track.at(i).timestamp);
    }

    // The same holds for the track on the map
    QCOMPARE(r.recorder.loadTrackPath(flight).size(), track.size());
}


void tst_FlightRecorder::exportDoesNotChangeTheTrackFile()
{
    Recording r;
    auto flight = r.record(flightAt(at(10, 0, 0)), trackFrom(at(10, 0, 10), 5));
    const auto before = r.content(flight.trackFile());
    QVERIFY(!before.isEmpty());

    flight.setPilotName(u"Test Pilot"_s);
    QVERIFY(!r.recorder.exportToIGC(flight).isEmpty());
    QCOMPARE(r.content(flight.trackFile()), before);
}


void tst_FlightRecorder::exportOfFileOfEarlierVersion()
{
    Recording r;
    r.write(u"track_20260601_100000.igc"_s, fileOfEarlierVersion);
    auto flight = flightAt(at(10, 0, 0));
    flight.setPilotName(u"Test Pilot"_s);
    flight.setTrackFile(u"track_20260601_100000.igc"_s);

    QCOMPARE(r.recorder.exportToIGC(flight), QByteArray("AXXXENR\r\n"
                                                        "HFDTEDATE:010626\r\n"
                                                        "HFPLTPILOTINCHARGE:Test Pilot\r\n"
                                                        "HFGIDGLIDERID:D-EULL\r\n"
                                                        "HFDTM100GPSDATUM:WGS-1984\r\n"
                                                        "HFFTYFRTYPE:Enroute Flight Navigation\r\n"
                                                        "HFALGALTGPS:GEO\r\n"
                                                        "B1000104801362N00749962EA0025000245\r\n"
                                                        "B1000254801578N00749962EA0027000265\r\n"
                                                        "B1000404801794N00749962EA0000000000\r\n"));

    // A file without date line: the date of the takeoff is all there is
    r.write(u"track_20260601_100000.igc"_s, "AXXENROUTE\r\nB1000104801362N00749962EA0025000245\r\n");
    QCOMPARE(lineStartingWith(r.recorder.exportToIGC(flight), "HFDTE"), QByteArray("HFDTEDATE:010626"));
}


void tst_FlightRecorder::exportLeavesOutIncompleteLines()
{
    // The app died while it wrote a B-record, and went on with the file
    // after the restart, see FlightRecorder::resumeFlight()
    Recording r;
    r.write(u"track_20260601_100000.igc"_s, "AXXXENR\r\n"
                                            "HFDTEDATE:010626\r\n"
                                            "B1000104801362N00749962EA0025000245\r\n"
                                            "B10002548015\r\n"
                                            "B1000404801794N00749962EA0029000285\n");
    auto flight = flightAt(at(10, 0, 0));
    flight.setTrackFile(u"track_20260601_100000.igc"_s);

    const auto igc = r.recorder.exportToIGC(flight);
    QCOMPARE(bRecords(igc), (QList<QByteArray> {"B1000104801362N00749962EA0025000245", "B1000404801794N00749962EA0029000285"}));
    QVERIFY(igc.endsWith("B1000404801794N00749962EA0029000285\r\n"));
    QCOMPARE(igc.count("\r\n"), igc.count('\n'));
}


void tst_FlightRecorder::exportWithoutTrackIsEmpty()
{
    Recording r;
    auto flight = flightAt(at(10, 0, 0));

    // The entry has no track
    QVERIFY(r.recorder.exportToIGC(flight).isEmpty());

    // The track file is gone
    flight.setTrackFile(u"track_20260601_100000.igc"_s);
    QVERIFY(r.recorder.exportToIGC(flight).isEmpty());

    // The track file has no fix: a header alone is not a track
    r.write(u"track_20260601_100000.igc"_s, "AXXXENR\r\nHFDTEDATE:010626\r\n");
    QVERIFY(r.recorder.exportToIGC(flight).isEmpty());
}


QTEST_GUILESS_MAIN(tst_FlightRecorder)
#include "tst_FlightRecorder.moc"
