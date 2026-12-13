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

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

#include "flightlog/FlightLogExportJSON.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;
using Flightlog::FlightLogExportJSON;

/* Tests for FlightLogExportJSON
 *
 * The class under test reads and writes the JSON exchange format of the
 * flight log. It needs nothing but Flight, of which these tests use only what
 * is defined in the header.
 */

namespace {

// A flight with every field set
auto sampleFlight() -> Flight
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTL"_s);
    flight.setDepartureCoordinate({48.0227, 7.8327});
    flight.setArrivalCoordinate({48.3693, 7.8277});
    flight.setStartTime(QDateTime({2026, 12, 6}, {10, 0, 0}, QTimeZone::UTC));
    flight.setLandingTime(QDateTime({2026, 12, 6}, {10, 25, 0}, QTimeZone::UTC));
    flight.setPilotName(u"Test Pilot"_s);
    flight.setAircraftCallsign(u"D-EULL"_s);
    flight.setComments(u"A comment"_s);
    flight.setLandingCount(2);
    flight.setTrackFile(u"track_20261206_100000.igc"_s);
    return flight;
}

// JSON content with the given version and flights; version 0 means "no
// version"
auto content(int version, const QJsonArray& flights) -> QByteArray
{
    QJsonObject root;
    root[u"content"_s] = u"flightLog"_s;
    if (version != 0) {
        root[u"version"_s] = version;
    }
    root[u"flights"_s] = flights;
    return QJsonDocument(root).toJson();
}

} // namespace


class tst_FlightLogExportJSON : public QObject
{
    Q_OBJECT

private slots:
    void roundTrip();
    void trackFileIsPartOfTheFormat();
    void notAFlightLog();
    void newerVersionIsNotRead();
    void contentWithoutVersionIsRead();
    void flightLogWithoutFlightsIsRead();
    void entryWithoutUuidGetsTheSameUuidEveryTime();
    void entryWithMalformedUuidGetsTheSameUuidEveryTime();
    void differentEntriesWithoutUuidGetDifferentUuids();
};


void tst_FlightLogExportJSON::roundTrip()
{
    const auto flight = sampleFlight();
    Flight other;
    other.setDepartureICAO(u"EDTL"_s);
    other.setStartTime(QDateTime({2026, 12, 6}, {11, 0, 0}, QTimeZone::UTC));

    auto result = FlightLogExportJSON::ReadResult::NotAFlightLog;
    const auto flights = FlightLogExportJSON::fromJSON(FlightLogExportJSON::toJSON(QList<Flight> {flight, other}), &result);
    QCOMPARE(result, FlightLogExportJSON::ReadResult::Ok);
    QCOMPARE(flights.size(), 2);

    const auto& read = flights.at(0);
    QCOMPARE(read.uuid(), flight.uuid());
    QCOMPARE(read.departureICAO(), flight.departureICAO());
    QCOMPARE(read.arrivalICAO(), flight.arrivalICAO());
    QCOMPARE(read.departureCoordinate(), flight.departureCoordinate());
    QCOMPARE(read.arrivalCoordinate(), flight.arrivalCoordinate());
    QCOMPARE(read.startTime(), flight.startTime());
    QCOMPARE(read.landingTime(), flight.landingTime());
    QCOMPARE(read.pilotName(), flight.pilotName());
    QCOMPARE(read.aircraftCallsign(), flight.aircraftCallsign());
    QCOMPARE(read.comments(), flight.comments());
    QCOMPARE(read.landingCount(), flight.landingCount());

    // A flight in progress has no landing
    QCOMPARE(flights.at(1).uuid(), other.uuid());
    QVERIFY(!flights.at(1).landingTime().isValid());
    QVERIFY(!flights.at(1).arrivalCoordinate().isValid());
}


void tst_FlightLogExportJSON::trackFileIsPartOfTheFormat()
{
    // FlightLog keeps flights in this format in a file of its own, and
    // needs the name of the track file there. It is FlightLog that leaves
    // the name out of an export.
    const auto flight = sampleFlight();
    const auto flights = FlightLogExportJSON::fromJSON(FlightLogExportJSON::toJSON(QList<Flight> {flight}));
    QCOMPARE(flights.size(), 1);
    QCOMPARE(flights.at(0).trackFile(), flight.trackFile());

    auto withoutTrack = flight;
    withoutTrack.setTrackFile({});
    QVERIFY(!FlightLogExportJSON::toJSON(withoutTrack).contains(u"trackFile"_s));
}


void tst_FlightLogExportJSON::notAFlightLog()
{
    auto result = FlightLogExportJSON::ReadResult::Ok;
    QVERIFY(FlightLogExportJSON::fromJSON("this is not JSON", &result).isEmpty());
    QCOMPARE(result, FlightLogExportJSON::ReadResult::NotAFlightLog);

    result = FlightLogExportJSON::ReadResult::Ok;
    QVERIFY(FlightLogExportJSON::fromJSON(R"({"content": "somethingElse", "flights": []})", &result).isEmpty());
    QCOMPARE(result, FlightLogExportJSON::ReadResult::NotAFlightLog);

    // The outcome is optional
    QVERIFY(FlightLogExportJSON::fromJSON("this is not JSON").isEmpty());
}


void tst_FlightLogExportJSON::newerVersionIsNotRead()
{
    const QJsonArray flights {FlightLogExportJSON::toJSON(sampleFlight())};

    auto result = FlightLogExportJSON::ReadResult::Ok;
    QVERIFY(FlightLogExportJSON::fromJSON(content(FlightLogExportJSON::formatVersion + 1, flights), &result).isEmpty());
    QCOMPARE(result, FlightLogExportJSON::ReadResult::NewerVersion);

    // The current version is read
    QCOMPARE(FlightLogExportJSON::fromJSON(content(FlightLogExportJSON::formatVersion, flights), &result).size(), 1);
    QCOMPARE(result, FlightLogExportJSON::ReadResult::Ok);
}


void tst_FlightLogExportJSON::contentWithoutVersionIsRead()
{
    const QJsonArray flights {FlightLogExportJSON::toJSON(sampleFlight())};

    auto result = FlightLogExportJSON::ReadResult::NotAFlightLog;
    QCOMPARE(FlightLogExportJSON::fromJSON(content(0, flights), &result).size(), 1);
    QCOMPARE(result, FlightLogExportJSON::ReadResult::Ok);
}


void tst_FlightLogExportJSON::flightLogWithoutFlightsIsRead()
{
    auto result = FlightLogExportJSON::ReadResult::NotAFlightLog;
    QVERIFY(FlightLogExportJSON::fromJSON(content(FlightLogExportJSON::formatVersion, {}), &result).isEmpty());
    QCOMPARE(result, FlightLogExportJSON::ReadResult::Ok);
}


void tst_FlightLogExportJSON::entryWithoutUuidGetsTheSameUuidEveryTime()
{
    auto entry = FlightLogExportJSON::toJSON(sampleFlight());
    entry.remove(u"uuid"_s);
    const auto json = content(FlightLogExportJSON::formatVersion, {entry});

    const auto first = FlightLogExportJSON::fromJSON(json);
    const auto second = FlightLogExportJSON::fromJSON(json);
    QCOMPARE(first.size(), 1);
    QCOMPARE(second.size(), 1);
    QVERIFY(!first.at(0).uuid().isNull());
    QCOMPARE(first.at(0).uuid(), second.at(0).uuid());

    // The rest of the entry is read as usual
    QCOMPARE(first.at(0).departureICAO(), u"EDTF"_s);
}


void tst_FlightLogExportJSON::entryWithMalformedUuidGetsTheSameUuidEveryTime()
{
    auto entry = FlightLogExportJSON::toJSON(sampleFlight());
    entry[u"uuid"_s] = u"not a uuid"_s;

    const auto first = FlightLogExportJSON::fromJSON(entry);
    const auto second = FlightLogExportJSON::fromJSON(entry);
    QVERIFY(!first.uuid().isNull());
    QCOMPARE(first.uuid(), second.uuid());
}


void tst_FlightLogExportJSON::differentEntriesWithoutUuidGetDifferentUuids()
{
    auto entry = FlightLogExportJSON::toJSON(sampleFlight());
    entry.remove(u"uuid"_s);
    auto otherEntry = entry;
    otherEntry[u"startTime"_s] = u"2026-12-06T12:00:00Z"_s;

    QVERIFY(FlightLogExportJSON::fromJSON(entry).uuid() != FlightLogExportJSON::fromJSON(otherEntry).uuid());
}


QTEST_GUILESS_MAIN(tst_FlightLogExportJSON)
#include "tst_FlightLogExportJSON.moc"
