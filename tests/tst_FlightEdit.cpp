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

#include <QTest>
#include <QTimeZone>

#include "flightlog/FlightEdit.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;
using Flightlog::FlightEdit;

using Error = FlightEdit::Error;
using Warning = FlightEdit::Warning;


namespace {

QDateTime utc(int year, int month, int day, int hour, int minute, int second = 0)
{
    return {QDate(year, month, day), QTime(hour, minute, second), QTimeZone::UTC};
}

// The time at which the user edits, unless a test says otherwise
const QDateTime now = utc(2026, 12, 7, 10, 10, 30);

// Coordinates from GPS fixes: near the airfields, but not their charted
// positions
const QGeoCoordinate nearEDTF {48.0230, 7.8330};
const QGeoCoordinate nearEDFE {49.9605, 8.6440};


// An ordinary flight, as the automatic recording stores it: times with
// seconds, coordinates from GPS fixes, a track file
Flight ordinaryFlight()
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDFE"_s);
    flight.setOffBlockTime(utc(2026, 11, 20, 9, 50, 12));
    flight.setStartTime(utc(2026, 11, 20, 10, 2, 33));
    flight.setLandingTime(utc(2026, 11, 20, 11, 17, 45));
    flight.setOnBlockTime(utc(2026, 11, 20, 11, 25, 3));
    flight.setPilotName(u"Ann"_s);
    flight.setAircraftCallsign(u"D-EULL"_s);
    flight.setComments(u"first solo"_s);
    flight.setLandingCount(2);
    flight.setDepartureCoordinate(nearEDTF);
    flight.setArrivalCoordinate(nearEDFE);
    flight.setTrackFile(u"track_20261120_100233.igc"_s);
    return flight;
}


// A flight that passes midnight UTC
Flight nightFlight()
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTL"_s);
    flight.setOffBlockTime(utc(2026, 11, 20, 23, 30, 0));
    flight.setStartTime(utc(2026, 11, 20, 23, 40, 10));
    flight.setLandingTime(utc(2026, 11, 21, 0, 35, 20));
    flight.setOnBlockTime(utc(2026, 11, 21, 0, 40, 0));
    flight.setLandingCount(1);
    return flight;
}


// Flights whose times the editor cannot produce. They can come from an
// import: the import does not check the order of the times.

// The landing is three days after the takeoff
Flight flightWithLateLanding()
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDFE"_s);
    flight.setStartTime(utc(2026, 11, 10, 10, 0, 30));
    flight.setLandingTime(utc(2026, 11, 13, 11, 0, 40));
    flight.setOnBlockTime(utc(2026, 11, 13, 11, 5, 0));
    flight.setLandingCount(1);
    return flight;
}

// The landing is before the takeoff
Flight flightWithLandingBeforeTakeoff()
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTF"_s);
    flight.setStartTime(utc(2026, 11, 9, 10, 0, 0));
    flight.setLandingTime(utc(2026, 11, 9, 9, 0, 0));
    flight.setLandingCount(1);
    return flight;
}

// Off-block is two days before the takeoff, on-block two days after the
// landing
Flight flightWithDistantBlockTimes()
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTL"_s);
    flight.setOffBlockTime(utc(2026, 11, 6, 9, 0, 10));
    flight.setStartTime(utc(2026, 11, 8, 10, 0, 0));
    flight.setLandingTime(utc(2026, 11, 8, 11, 0, 0));
    flight.setOnBlockTime(utc(2026, 11, 10, 12, 0, 20));
    flight.setLandingCount(1);
    return flight;
}


// What the user does: replace the content of a field, as the text field
// reports it while the user clears it and types, character by character
void type(FlightEdit& edit, FlightEdit::Field field, const QString& text)
{
    edit.setText(field, {}, now);
    for (qsizetype length = 1; length <= text.size(); length++) {
        edit.setText(field, text.left(length), now);
    }
}


// The first difference between two flights, or an empty string if they are
// equal. Flight::operator==() is not available here, see CMakeLists.txt.
QString difference(const Flight& a, const Flight& b)
{
    auto time = [](const QDateTime& dt) { return dt.isValid() ? dt.toUTC().toString(Qt::ISODateWithMs) : u"none"_s; };
    auto position = [](const QGeoCoordinate& c) { return c.isValid() ? c.toString(QGeoCoordinate::Degrees) : u"none"_s; };
    const QList<std::tuple<QString, QString, QString>> fields {
        {u"uuid"_s, a.uuidString(), b.uuidString()},
        {u"departure"_s, a.departureICAO(), b.departureICAO()},
        {u"arrival"_s, a.arrivalICAO(), b.arrivalICAO()},
        {u"off-block"_s, time(a.offBlockTime()), time(b.offBlockTime())},
        {u"takeoff"_s, time(a.startTime()), time(b.startTime())},
        {u"landing"_s, time(a.landingTime()), time(b.landingTime())},
        {u"on-block"_s, time(a.onBlockTime()), time(b.onBlockTime())},
        {u"pilot"_s, a.pilotName(), b.pilotName()},
        {u"callsign"_s, a.aircraftCallsign(), b.aircraftCallsign()},
        {u"comments"_s, a.comments(), b.comments()},
        {u"landings"_s, QString::number(a.landingCount()), QString::number(b.landingCount())},
        {u"departure coordinate"_s, position(a.departureCoordinate()), position(b.departureCoordinate())},
        {u"arrival coordinate"_s, position(a.arrivalCoordinate()), position(b.arrivalCoordinate())},
        {u"track file"_s, a.trackFile(), b.trackFile()},
    };
    for (const auto& [name, valueA, valueB] : fields) {
        if (valueA != valueB) {
            return u"%1: %2 / %3"_s.arg(name, valueA, valueB);
        }
    }
    return {};
}

} // namespace


class tst_FlightEdit : public QObject
{
    Q_OBJECT

private slots:
    // What the fields show
    void fieldsOfAStoredFlight();
    void fieldsOfANewFlight();
    void flightWithoutLandingCountShowsOne();
    void editorWithoutFlightIsEmpty();

    // Nothing is changed
    void unchangedFlightIsUnchanged();
    void unchangedFlightOverMidnightIsUnchanged();

    // Formats
    void timeFormats_data();
    void timeFormats();
    void dateFormats_data();
    void dateFormats();

    // Times
    void changedTimeIsTakenAtTheFullMinute();
    void timeRetypedToTheSameMinuteKeepsItsSeconds();
    void landingBeforeTakeoffIsOnTheNextDay();
    void offBlockAfterTakeoffIsOnThePreviousDay();
    void onBlockIsNotBeforeTheLanding();
    void onBlockWithoutLandingIsNotBeforeTheTakeoff();
    void emptyTimesAreRemoved();
    void pickedDateMovesAllTimes();
    void withoutTakeoffAllTimesAreOnTheDate();

    // Errors
    void invalidDate();
    void invalidTimes();
    void noTakeoffTime();
    void timesInTheFuture_data();
    void timesInTheFuture();
    void futureIsLaterThanNow();
    void landingCounts_data();
    void landingCounts();
    void errorsComeInTheOrderOfTheFields();

    // Warnings
    void noDeparture();
    void noArrival();
    void longTaxiOut();
    void longFlight();
    void longTaxiIn();
    void warningsComeInTheOrderOfTheFields();

    // Other fields
    void airfieldsAreNormalized();
    void detailsAreTaken();
    void identityAndTrackAreKept();

    // Coordinates
    void coordinateIsKeptWithItsAirfield();
    void coordinateIsDroppedWhenTheAirfieldChanges();

    // The automatic date of a new flight
    void takeoffEarlierTodayIsToday();
    void takeoffLaterThanNowIsYesterday();
    void dateFollowsEveryChangeOfTheTakeoff();
    void invalidTakeoffLeavesTheDate();
    void pickedDateEndsTheAutomaticDate();
    void dateOfAStoredFlightIsNotAutomatic();
    void newFlightAroundMidnight();

    // Times that the editor cannot produce
    void lateLandingStaysWhenAnotherFieldIsEdited();
    void landingBeforeTakeoffStaysWhenAnotherFieldIsEdited();
    void distantBlockTimesStayWhenAnotherFieldIsEdited();
    void unusualTimeIsShownAsItIs();
    void unusualFlightIsUnchangedIfNothingIsEdited();
    void storedTimesInTheWrongOrder();
    void retypedTimeIsPlacedAroundTheTakeoff();
    void touchedFieldStaysTouched();
    void restoredTextWithoutChangeIsNotTouched();
    void changedTakeoffPlacesTheOtherTimes();
    void pickedDatePlacesTheOtherTimes();
    void changedLandingPlacesTheOnBlockTime();
    void retypedOnBlockFollowsTheStoredLanding();
    void retypedOffBlockLeavesTheOtherTimes();
};


//
// What the fields show
//

void tst_FlightEdit::fieldsOfAStoredFlight()
{
    const FlightEdit edit(ordinaryFlight(), now);

    QCOMPARE(edit.text(FlightEdit::Departure), u"EDTF"_s);
    QCOMPARE(edit.text(FlightEdit::Arrival), u"EDFE"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-11-20"_s);
    // Times are cut to the full minute, not rounded
    QCOMPARE(edit.text(FlightEdit::OffBlock), u"09:50"_s);
    QCOMPARE(edit.text(FlightEdit::Takeoff), u"10:02"_s);
    QCOMPARE(edit.text(FlightEdit::Landing), u"11:17"_s);
    QCOMPARE(edit.text(FlightEdit::OnBlock), u"11:25"_s);
    QCOMPARE(edit.text(FlightEdit::Pilot), u"Ann"_s);
    QCOMPARE(edit.text(FlightEdit::Callsign), u"D-EULL"_s);
    QCOMPARE(edit.text(FlightEdit::Comments), u"first solo"_s);
    QCOMPARE(edit.text(FlightEdit::Landings), u"2"_s);
    QVERIFY(!edit.dateIsAutomatic());
    QCOMPARE(difference(edit.original(), ordinaryFlight()).section(u':', 0, 0), u"uuid"_s);
}


void tst_FlightEdit::fieldsOfANewFlight()
{
    const auto flight = FlightEdit::newFlight(u"edtl"_s, u"EDTF"_s, u"D-EULL"_s);
    QCOMPARE(flight.departureICAO(), u"EDTL"_s);
    QCOMPARE(flight.landingCount(), 1);
    QVERIFY(!flight.startTime().isValid());

    const FlightEdit edit(flight, now);
    QCOMPARE(edit.text(FlightEdit::Departure), u"EDTL"_s);
    QCOMPARE(edit.text(FlightEdit::Arrival), u"EDTF"_s);
    // The current day
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    QVERIFY(edit.dateIsAutomatic());
    QCOMPARE(edit.text(FlightEdit::OffBlock), QString());
    QCOMPARE(edit.text(FlightEdit::Takeoff), QString());
    QCOMPARE(edit.text(FlightEdit::Landing), QString());
    QCOMPARE(edit.text(FlightEdit::OnBlock), QString());
    QCOMPARE(edit.text(FlightEdit::Pilot), QString());
    QCOMPARE(edit.text(FlightEdit::Callsign), u"D-EULL"_s);
    QCOMPARE(edit.text(FlightEdit::Landings), u"1"_s);

    // The current day is a day in UTC
    const QDateTime lateEvening(QDate(2026, 12, 7), QTime(23, 30), QTimeZone::fromSecondsAheadOfUtc(-2 * 3600));
    QCOMPARE(FlightEdit(flight, lateEvening).text(FlightEdit::Date), u"2026-12-08"_s);
}


void tst_FlightEdit::flightWithoutLandingCountShowsOne()
{
    auto flight = ordinaryFlight();
    flight.setLandingCount(0);
    const FlightEdit edit(flight, now);

    QCOMPARE(edit.text(FlightEdit::Landings), u"1"_s);
    QCOMPARE(edit.result(now).flight.landingCount(), 1);
}


void tst_FlightEdit::editorWithoutFlightIsEmpty()
{
    const FlightEdit edit;

    QCOMPARE(edit.text(FlightEdit::Date), QString());
    QCOMPARE(edit.text(FlightEdit::Landings), QString());
    const auto result = edit.result(now);
    QCOMPARE(result.errors, (QList<Error> {Error::InvalidDate, Error::NoTakeoffTime}));
}


//
// Nothing is changed
//

void tst_FlightEdit::unchangedFlightIsUnchanged()
{
    const auto flight = ordinaryFlight();
    const FlightEdit edit(flight, now);
    const auto result = edit.result(now);

    // Seconds, coordinates, identity and track file included
    QCOMPARE(difference(result.flight, flight), QString());
    QCOMPARE(result.errors, QList<Error>());
    QCOMPARE(result.warnings, QList<Warning>());
    QVERIFY(result.dateValid);
    QVERIFY(result.landingsAcceptable);
    for (const auto& time : {result.offBlock, result.takeoff, result.landing, result.onBlock}) {
        QVERIFY(time.acceptable());
        QVERIFY(!time.inFuture());
        QCOMPARE(time.dayOffset(), 0);
    }
    QCOMPARE(result.offBlock.time(), flight.offBlockTime());
    QCOMPARE(result.takeoff.time(), flight.startTime());
    QCOMPARE(result.landing.time(), flight.landingTime());
    QCOMPARE(result.onBlock.time(), flight.onBlockTime());
}


void tst_FlightEdit::unchangedFlightOverMidnightIsUnchanged()
{
    const auto flight = nightFlight();
    const FlightEdit edit(flight, now);
    const auto result = edit.result(now);

    QCOMPARE(edit.text(FlightEdit::Date), u"2026-11-20"_s);
    QCOMPARE(edit.text(FlightEdit::Landing), u"00:35"_s);
    QCOMPARE(difference(result.flight, flight), QString());
    QCOMPARE(result.offBlock.dayOffset(), 0);
    QCOMPARE(result.takeoff.dayOffset(), 0);
    QCOMPARE(result.landing.dayOffset(), 1);
    QCOMPARE(result.onBlock.dayOffset(), 1);
    QCOMPARE(result.warnings, QList<Warning>());
}


//
// Formats
//

void tst_FlightEdit::timeFormats_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("valid");
    QTest::addColumn<QString>("normalized");

    QTest::newRow("HH:mm") << u"09:05"_s << true << u"09:05"_s;
    QTest::newRow("H:mm") << u"9:05"_s << true << u"09:05"_s;
    QTest::newRow("HHmm") << u"0905"_s << true << u"09:05"_s;
    QTest::newRow("Hmm") << u"905"_s << true << u"09:05"_s;
    QTest::newRow("midnight") << u"0000"_s << true << u"00:00"_s;
    QTest::newRow("last minute") << u"23:59"_s << true << u"23:59"_s;
    QTest::newRow("white space") << u" 9:05 "_s << true << u"09:05"_s;
    QTest::newRow("empty") << QString() << false << QString();
    QTest::newRow("hour 24") << u"24:00"_s << false << u"24:00"_s;
    QTest::newRow("minute 60") << u"1260"_s << false << u"1260"_s;
    QTest::newRow("one digit minute") << u"9:7"_s << false << u"9:7"_s;
    QTest::newRow("hour only") << u"12"_s << false << u"12"_s;
    QTest::newRow("half typed") << u"12:"_s << false << u"12:"_s;
    QTest::newRow("five digits") << u"12345"_s << false << u"12345"_s;
    QTest::newRow("seconds") << u"12:30:15"_s << false << u"12:30:15"_s;
    QTest::newRow("letters") << u"noon"_s << false << u"noon"_s;
}


void tst_FlightEdit::timeFormats()
{
    QFETCH(QString, text);
    QFETCH(bool, valid);
    QFETCH(QString, normalized);

    QCOMPARE(FlightEdit::isValidTime(text), valid);
    QCOMPARE(FlightEdit::normalizedTime(text), normalized);
}


void tst_FlightEdit::dateFormats_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("valid");

    QTest::newRow("date") << u"2026-11-20"_s << true;
    QTest::newRow("leap day") << u"2028-02-29"_s << true;
    QTest::newRow("white space") << u" 2026-11-20 "_s << true;
    QTest::newRow("empty") << QString() << false;
    QTest::newRow("no leap day") << u"2026-02-29"_s << false;
    QTest::newRow("day 31") << u"2026-11-31"_s << false;
    QTest::newRow("month 13") << u"2026-13-01"_s << false;
    QTest::newRow("short month") << u"2026-2-03"_s << false;
    QTest::newRow("other order") << u"20.11.2026"_s << false;
    QTest::newRow("with time") << u"2026-11-20T10:00"_s << false;
}


void tst_FlightEdit::dateFormats()
{
    QFETCH(QString, text);
    QFETCH(bool, valid);

    QCOMPARE(FlightEdit::isValidDate(text), valid);
}


//
// Times
//

void tst_FlightEdit::changedTimeIsTakenAtTheFullMinute()
{
    const auto flight = ordinaryFlight();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Landing, u"1120"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 20, 11, 20, 0));
    // The other times keep their seconds
    QCOMPARE(result.flight.offBlockTime(), flight.offBlockTime());
    QCOMPARE(result.flight.startTime(), flight.startTime());
    QCOMPARE(result.flight.onBlockTime(), flight.onBlockTime());
    QCOMPARE(result.errors, QList<Error>());
}


void tst_FlightEdit::timeRetypedToTheSameMinuteKeepsItsSeconds()
{
    const auto flight = ordinaryFlight();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Takeoff, u"1005"_s);
    type(edit, FlightEdit::Takeoff, u"10:02"_s);
    type(edit, FlightEdit::Landing, u"1117"_s);

    QCOMPARE(difference(edit.result(now).flight, flight), QString());
}


void tst_FlightEdit::landingBeforeTakeoffIsOnTheNextDay()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Landing, u"0930"_s);
    type(edit, FlightEdit::OnBlock, QString());
    const auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 21, 9, 30));
    QCOMPARE(result.landing.dayOffset(), 1);
    QCOMPARE(result.errors, QList<Error>());
    // This is how the user notices a landing time that is mistyped
    QCOMPARE(result.warnings, QList<Warning> {Warning::LongFlight});

    // A landing at the minute of the takeoff is on the same day
    type(edit, FlightEdit::Landing, u"1002"_s);
    QCOMPARE(edit.result(now).flight.landingTime(), utc(2026, 11, 20, 10, 2));
    QCOMPARE(edit.result(now).landing.dayOffset(), 0);
}


void tst_FlightEdit::offBlockAfterTakeoffIsOnThePreviousDay()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OffBlock, u"1100"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.offBlockTime(), utc(2026, 11, 19, 11, 0));
    QCOMPARE(result.offBlock.dayOffset(), -1);
    QCOMPARE(result.errors, QList<Error>());
    QCOMPARE(result.warnings, QList<Warning> {Warning::LongTaxiOut});

    // An off-block time at the minute of the takeoff is on the same day
    type(edit, FlightEdit::OffBlock, u"1002"_s);
    QCOMPARE(edit.result(now).flight.offBlockTime(), utc(2026, 11, 20, 10, 2));
    QCOMPARE(edit.result(now).offBlock.dayOffset(), 0);
    QCOMPARE(edit.result(now).warnings, QList<Warning>());
}


void tst_FlightEdit::onBlockIsNotBeforeTheLanding()
{
    // Earlier in the day than the landing: the next day
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OnBlock, u"1000"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 21, 10, 0));
    QCOMPARE(edit.result(now).onBlock.dayOffset(), 1);

    // At the minute of the landing: the same day. The landing keeps its
    // seconds, so that it is 45 seconds after the on-block time.
    type(edit, FlightEdit::OnBlock, u"1117"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 20, 11, 17));

    // The landing is on the next day, and the on-block time follows it
    FlightEdit night(nightFlight(), now);
    type(night, FlightEdit::OnBlock, u"0050"_s);
    QCOMPARE(night.result(now).flight.onBlockTime(), utc(2026, 11, 21, 0, 50));
    QCOMPARE(night.result(now).onBlock.dayOffset(), 1);

    // The landing is on the next day, and the on-block time is earlier in
    // the day than the landing: two days after the takeoff
    type(night, FlightEdit::OnBlock, u"0030"_s);
    QCOMPARE(night.result(now).flight.onBlockTime(), utc(2026, 11, 22, 0, 30));
    QCOMPARE(night.result(now).onBlock.dayOffset(), 2);
}


void tst_FlightEdit::onBlockWithoutLandingIsNotBeforeTheTakeoff()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Landing, QString());
    type(edit, FlightEdit::OnBlock, u"0900"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 21, 9, 0));

    type(edit, FlightEdit::OnBlock, u"1200"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 20, 12, 0));
}


void tst_FlightEdit::emptyTimesAreRemoved()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OffBlock, QString());
    type(edit, FlightEdit::Landing, QString());
    type(edit, FlightEdit::OnBlock, u"  "_s);
    const auto result = edit.result(now);

    QVERIFY(!result.flight.offBlockTime().isValid());
    QVERIFY(!result.flight.landingTime().isValid());
    QVERIFY(!result.flight.onBlockTime().isValid());
    QCOMPARE(result.flight.startTime(), ordinaryFlight().startTime());
    QCOMPARE(result.errors, QList<Error>());
    QVERIFY(result.landing.acceptable());
    QVERIFY(result.onBlock.acceptable());
    QCOMPARE(result.landing.dayOffset(), 0);
}


void tst_FlightEdit::pickedDateMovesAllTimes()
{
    FlightEdit edit(nightFlight(), now);
    edit.pickDate(u"2026-11-25"_s);
    const auto result = edit.result(now);

    // The picked date is the date of the takeoff. The times of day stay, at
    // the full minute.
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-11-25"_s);
    QCOMPARE(result.flight.offBlockTime(), utc(2026, 11, 25, 23, 30));
    QCOMPARE(result.flight.startTime(), utc(2026, 11, 25, 23, 40));
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 26, 0, 35));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 26, 0, 40));
    QCOMPARE(result.errors, QList<Error>());
}


void tst_FlightEdit::withoutTakeoffAllTimesAreOnTheDate()
{
    FlightEdit edit(nightFlight(), now);
    type(edit, FlightEdit::Takeoff, QString());
    const auto result = edit.result(now);

    QVERIFY(!result.flight.startTime().isValid());
    QCOMPARE(result.flight.offBlockTime(), utc(2026, 11, 20, 23, 30));
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 20, 0, 35));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 20, 0, 40));
    QCOMPARE(result.landing.dayOffset(), 0);
}


//
// Errors
//

void tst_FlightEdit::invalidDate()
{
    FlightEdit edit(ordinaryFlight(), now);
    edit.pickDate(u"2026-02-30"_s);
    const auto result = edit.result(now);

    QVERIFY(!result.dateValid);
    QCOMPARE(result.errors, QList<Error> {Error::InvalidDate});
    // Without date there are no times
    QVERIFY(!result.flight.startTime().isValid());
    QVERIFY(!result.flight.landingTime().isValid());
    // The fields themselves are in order
    QVERIFY(result.takeoff.acceptable());
}


void tst_FlightEdit::invalidTimes()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OffBlock, u"9:7"_s);
    type(edit, FlightEdit::Takeoff, u"2500"_s);
    type(edit, FlightEdit::Landing, u"1260"_s);
    type(edit, FlightEdit::OnBlock, u"99"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.errors,
             (QList<Error> {Error::InvalidOffBlockTime, Error::InvalidTakeoffTime, Error::InvalidLandingTime, Error::InvalidOnBlockTime}));
    QVERIFY(!result.offBlock.acceptable());
    QVERIFY(!result.takeoff.acceptable());
    QVERIFY(!result.landing.acceptable());
    QVERIFY(!result.onBlock.acceptable());
    QVERIFY(!result.flight.offBlockTime().isValid());
    QVERIFY(!result.flight.startTime().isValid());

    // One invalid time does not affect the others
    FlightEdit other(ordinaryFlight(), now);
    type(other, FlightEdit::Landing, u"11:"_s);
    QCOMPARE(other.result(now).errors, QList<Error> {Error::InvalidLandingTime});
    QCOMPARE(other.result(now).flight.onBlockTime(), ordinaryFlight().onBlockTime());
}


void tst_FlightEdit::noTakeoffTime()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Takeoff, QString());
    auto result = edit.result(now);
    QCOMPARE(result.errors, QList<Error> {Error::NoTakeoffTime});
    // An empty field is not an invalid time
    QVERIFY(result.takeoff.acceptable());

    edit.setText(FlightEdit::Takeoff, u"  "_s, now);
    QCOMPARE(edit.result(now).errors, QList<Error> {Error::NoTakeoffTime});
}


void tst_FlightEdit::timesInTheFuture_data()
{
    QTest::addColumn<QString>("offBlock");
    QTest::addColumn<QString>("takeoff");
    QTest::addColumn<QString>("landing");
    QTest::addColumn<QString>("onBlock");
    QTest::addColumn<Error>("error");
    QTest::addColumn<int>("timesInFuture");

    // The flight is on the day of 'now', which is 10:10:30
    QTest::newRow("on-block") << u"0900"_s << u"0910"_s << u"1000"_s << u"1011"_s << Error::OnBlockTimeInFuture << 1;
    QTest::newRow("landing") << u"0900"_s << u"0910"_s << u"1100"_s << u"1105"_s << Error::LandingTimeInFuture << 2;
    QTest::newRow("landing, no on-block") << u"0900"_s << u"0910"_s << u"1100"_s << QString() << Error::LandingTimeInFuture << 1;
    QTest::newRow("takeoff") << u"0900"_s << u"1030"_s << u"1100"_s << u"1105"_s << Error::TakeoffTimeInFuture << 3;
    QTest::newRow("takeoff only") << QString() << u"1030"_s << QString() << QString() << Error::TakeoffTimeInFuture << 1;
    QTest::newRow("off-block") << u"1020"_s << u"1030"_s << u"1100"_s << u"1105"_s << Error::OffBlockTimeInFuture << 4;
    // The landing is earlier in the day than the takeoff, and so on the next day
    QTest::newRow("landing on the next day") << QString() << u"0910"_s << u"0900"_s << QString() << Error::LandingTimeInFuture << 1;
}


void tst_FlightEdit::timesInTheFuture()
{
    QFETCH(QString, offBlock);
    QFETCH(QString, takeoff);
    QFETCH(QString, landing);
    QFETCH(QString, onBlock);
    QFETCH(Error, error);
    QFETCH(int, timesInFuture);

    FlightEdit edit(ordinaryFlight(), now);
    edit.pickDate(u"2026-12-07"_s);
    type(edit, FlightEdit::OffBlock, offBlock);
    type(edit, FlightEdit::Takeoff, takeoff);
    type(edit, FlightEdit::Landing, landing);
    type(edit, FlightEdit::OnBlock, onBlock);
    const auto result = edit.result(now);

    // Only the first time in the future is named
    QCOMPARE(result.errors, QList<Error> {error});
    // All of them are marked
    int marked = 0;
    for (const auto& time : {result.offBlock, result.takeoff, result.landing, result.onBlock}) {
        marked += time.inFuture() ? 1 : 0;
    }
    QCOMPARE(marked, timesInFuture);
}


void tst_FlightEdit::futureIsLaterThanNow()
{
    FlightEdit edit(ordinaryFlight(), now);
    edit.pickDate(u"2026-12-07"_s);
    type(edit, FlightEdit::OffBlock, QString());
    type(edit, FlightEdit::Landing, QString());
    type(edit, FlightEdit::OnBlock, QString());

    // 'now' is 10:10:30. The current minute has begun and is not in the
    // future.
    type(edit, FlightEdit::Takeoff, u"1010"_s);
    QCOMPARE(edit.result(now).errors, QList<Error>());
    QVERIFY(!edit.result(now).takeoff.inFuture());

    type(edit, FlightEdit::Takeoff, u"1011"_s);
    QCOMPARE(edit.result(now).errors, QList<Error> {Error::TakeoffTimeInFuture});
    QVERIFY(edit.result(now).takeoff.inFuture());

    // A minute later, the same content is in order
    QCOMPARE(edit.result(now.addSecs(60)).errors, QList<Error>());
}


void tst_FlightEdit::landingCounts_data()
{
    QTest::addColumn<QString>("text");
    QTest::addColumn<bool>("acceptable");
    QTest::addColumn<int>("landings");

    QTest::newRow("empty") << QString() << true << 1;
    QTest::newRow("1") << u"1"_s << true << 1;
    QTest::newRow("5") << u"5"_s << true << 5;
    QTest::newRow("99") << u"99"_s << true << 99;
    QTest::newRow("leading zero") << u"07"_s << true << 7;
    QTest::newRow("0") << u"0"_s << false << 1;
    QTest::newRow("100") << u"100"_s << false << 1;
    QTest::newRow("negative") << u"-1"_s << false << 1;
    QTest::newRow("fraction") << u"1.5"_s << false << 1;
    QTest::newRow("letters") << u"two"_s << false << 1;
    QTest::newRow("blank") << u" "_s << false << 1;
}


void tst_FlightEdit::landingCounts()
{
    QFETCH(QString, text);
    QFETCH(bool, acceptable);
    QFETCH(int, landings);

    FlightEdit edit(ordinaryFlight(), now);
    edit.setText(FlightEdit::Landings, text, now);
    const auto result = edit.result(now);

    QCOMPARE(result.landingsAcceptable, acceptable);
    QCOMPARE(result.errors, acceptable ? QList<Error>() : QList<Error> {Error::InvalidLandingCount});
    QCOMPARE(result.flight.landingCount(), landings);
}


void tst_FlightEdit::errorsComeInTheOrderOfTheFields()
{
    FlightEdit edit(ordinaryFlight(), now);
    edit.pickDate(u"tomorrow"_s);
    type(edit, FlightEdit::OffBlock, u"x"_s);
    type(edit, FlightEdit::Takeoff, QString());
    type(edit, FlightEdit::Landing, u"25:00"_s);
    type(edit, FlightEdit::OnBlock, u"1"_s);
    type(edit, FlightEdit::Landings, u"0"_s);

    QCOMPARE(edit.result(now).errors,
             (QList<Error> {Error::InvalidDate, Error::InvalidOffBlockTime, Error::NoTakeoffTime, Error::InvalidLandingTime,
                            Error::InvalidOnBlockTime, Error::InvalidLandingCount}));

    // A time in the future is named after the invalid times and before the
    // number of landings
    FlightEdit other(ordinaryFlight(), now);
    other.pickDate(u"2030-01-01"_s);
    type(other, FlightEdit::OffBlock, u"x"_s);
    type(other, FlightEdit::Landings, u"0"_s);
    QCOMPARE(other.result(now).errors,
             (QList<Error> {Error::InvalidOffBlockTime, Error::TakeoffTimeInFuture, Error::InvalidLandingCount}));
}


//
// Warnings
//

void tst_FlightEdit::noDeparture()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Departure, u"  "_s);
    const auto result = edit.result(now);

    QCOMPARE(result.warnings, QList<Warning> {Warning::NoDeparture});
    // A warning does not keep the flight from being saved
    QCOMPARE(result.errors, QList<Error>());
    QCOMPARE(result.flight.departureICAO(), QString());
}


void tst_FlightEdit::noArrival()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Arrival, QString());
    QCOMPARE(edit.result(now).warnings, QList<Warning> {Warning::NoArrival});

    // A flight without landing time may still be in progress
    type(edit, FlightEdit::Landing, QString());
    type(edit, FlightEdit::OnBlock, QString());
    QCOMPARE(edit.result(now).warnings, QList<Warning>());
}


void tst_FlightEdit::longTaxiOut()
{
    // The takeoff is at 10:02:33
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OffBlock, u"0903"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning>());

    type(edit, FlightEdit::OffBlock, u"0902"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning> {Warning::LongTaxiOut});
}


void tst_FlightEdit::longFlight()
{
    // The takeoff is at 10:02:33
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OnBlock, QString());
    type(edit, FlightEdit::Landing, u"2202"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning>());

    type(edit, FlightEdit::Landing, u"2203"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning> {Warning::LongFlight});
}


void tst_FlightEdit::longTaxiIn()
{
    // The landing is at 11:17:45
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::OnBlock, u"1217"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning>());

    type(edit, FlightEdit::OnBlock, u"1218"_s);
    QCOMPARE(edit.result(now).warnings, QList<Warning> {Warning::LongTaxiIn});
}


void tst_FlightEdit::warningsComeInTheOrderOfTheFields()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Departure, QString());
    type(edit, FlightEdit::Arrival, QString());
    type(edit, FlightEdit::OffBlock, u"0800"_s);
    type(edit, FlightEdit::Landing, u"0930"_s);
    type(edit, FlightEdit::OnBlock, u"1200"_s);

    QCOMPARE(edit.result(now).warnings,
             (QList<Warning> {Warning::NoDeparture, Warning::NoArrival, Warning::LongTaxiOut, Warning::LongFlight, Warning::LongTaxiIn}));
}


//
// Other fields
//

void tst_FlightEdit::airfieldsAreNormalized()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Departure, u" edtl "_s);
    type(edit, FlightEdit::Arrival, u" Wiese bei Kirchzarten "_s);
    const auto result = edit.result(now);

    // A code is stored in upper case, a name as it was entered
    QCOMPARE(result.flight.departureICAO(), u"EDTL"_s);
    QCOMPARE(result.flight.arrivalICAO(), u"Wiese bei Kirchzarten"_s);
}


void tst_FlightEdit::detailsAreTaken()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Pilot, u"Bob"_s);
    type(edit, FlightEdit::Callsign, u"D-KEBE"_s);
    type(edit, FlightEdit::Comments, QString());
    type(edit, FlightEdit::Landings, u"12"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.pilotName(), u"Bob"_s);
    QCOMPARE(result.flight.aircraftCallsign(), u"D-KEBE"_s);
    QCOMPARE(result.flight.comments(), QString());
    QCOMPARE(result.flight.landingCount(), 12);
    QCOMPARE(edit.text(FlightEdit::Pilot), u"Bob"_s);
}


void tst_FlightEdit::identityAndTrackAreKept()
{
    const auto flight = ordinaryFlight();
    FlightEdit edit(flight, now);
    edit.pickDate(u"2026-10-03"_s);
    type(edit, FlightEdit::Departure, u"EDTL"_s);
    type(edit, FlightEdit::Arrival, u"EDTF"_s);
    type(edit, FlightEdit::OffBlock, u"0755"_s);
    type(edit, FlightEdit::Takeoff, u"0805"_s);
    type(edit, FlightEdit::Landing, u"0915"_s);
    type(edit, FlightEdit::OnBlock, u"0920"_s);
    type(edit, FlightEdit::Pilot, u"Carl"_s);
    type(edit, FlightEdit::Callsign, u"D-KEBE"_s);
    type(edit, FlightEdit::Comments, u"all new"_s);
    type(edit, FlightEdit::Landings, u"4"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.uuid(), flight.uuid());
    QCOMPARE(result.flight.trackFile(), flight.trackFile());
    QCOMPARE(result.flight.startTime(), utc(2026, 10, 3, 8, 5));
    QCOMPARE(result.errors, QList<Error>());

    // A new flight keeps the identity that it got when it was created
    const auto added = FlightEdit::newFlight(u"EDTF"_s, QString(), QString());
    FlightEdit addition(added, now);
    type(addition, FlightEdit::Takeoff, u"0900"_s);
    QCOMPARE(addition.result(now).flight.uuid(), added.uuid());
}


//
// Coordinates
//

void tst_FlightEdit::coordinateIsKeptWithItsAirfield()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Pilot, u"Bob"_s);
    type(edit, FlightEdit::Landing, u"1130"_s);
    // The same code, as the user might type it
    type(edit, FlightEdit::Departure, u" edtf"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.departureICAO(), u"EDTF"_s);
    QCOMPARE(result.flight.departureCoordinate(), nearEDTF);
    QCOMPARE(result.flight.arrivalCoordinate(), nearEDFE);
}


void tst_FlightEdit::coordinateIsDroppedWhenTheAirfieldChanges()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Arrival, u"EDTL"_s);
    auto result = edit.result(now);

    // The coordinate of the old airfield is not the coordinate of the new
    // one. This class does not look up the new one.
    QVERIFY(!result.flight.arrivalCoordinate().isValid());
    QCOMPARE(result.flight.departureCoordinate(), nearEDTF);

    // Back to the old airfield: the coordinate from the GPS fix is back
    type(edit, FlightEdit::Arrival, u"EDFE"_s);
    QCOMPARE(edit.result(now).flight.arrivalCoordinate(), nearEDFE);

    type(edit, FlightEdit::Departure, QString());
    QVERIFY(!edit.result(now).flight.departureCoordinate().isValid());
}


//
// The automatic date of a new flight
//

void tst_FlightEdit::takeoffEarlierTodayIsToday()
{
    FlightEdit edit(FlightEdit::newFlight(u"EDTF"_s, QString(), QString()), now);
    type(edit, FlightEdit::Takeoff, u"0915"_s);

    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    QCOMPARE(edit.result(now).flight.startTime(), utc(2026, 12, 7, 9, 15));
    QCOMPARE(edit.result(now).errors, QList<Error>());

    // 'now' is 10:10:30. The current minute is not in the future.
    type(edit, FlightEdit::Takeoff, u"1010"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
}


void tst_FlightEdit::takeoffLaterThanNowIsYesterday()
{
    FlightEdit edit(FlightEdit::newFlight(u"EDTF"_s, QString(), QString()), now);
    type(edit, FlightEdit::Takeoff, u"1011"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);

    type(edit, FlightEdit::Takeoff, u"2350"_s);
    type(edit, FlightEdit::Landing, u"0040"_s);
    const auto result = edit.result(now);

    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
    QCOMPARE(result.flight.startTime(), utc(2026, 12, 6, 23, 50));
    QCOMPARE(result.flight.landingTime(), utc(2026, 12, 7, 0, 40));
    QCOMPARE(result.errors, QList<Error>());
    QCOMPARE(result.warnings, QList<Warning> {Warning::NoArrival});
}


void tst_FlightEdit::dateFollowsEveryChangeOfTheTakeoff()
{
    FlightEdit edit(FlightEdit::newFlight(QString(), QString(), QString()), now);

    type(edit, FlightEdit::Takeoff, u"2300"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
    type(edit, FlightEdit::Takeoff, u"0800"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    type(edit, FlightEdit::Takeoff, u"2300"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
    QVERIFY(edit.dateIsAutomatic());

    // The other fields do not move the date
    type(edit, FlightEdit::Landing, u"0800"_s);
    type(edit, FlightEdit::OffBlock, u"0800"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
}


void tst_FlightEdit::invalidTakeoffLeavesTheDate()
{
    FlightEdit edit(FlightEdit::newFlight(QString(), QString(), QString()), now);
    type(edit, FlightEdit::Takeoff, u"2300"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);

    // Clearing the field, or a time that is not complete, does not move the
    // date back
    edit.setText(FlightEdit::Takeoff, QString(), now);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
    edit.setText(FlightEdit::Takeoff, u"08:"_s, now);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-06"_s);
}


void tst_FlightEdit::pickedDateEndsTheAutomaticDate()
{
    FlightEdit edit(FlightEdit::newFlight(QString(), QString(), QString()), now);
    type(edit, FlightEdit::Takeoff, u"2300"_s);
    edit.pickDate(u"2026-12-07"_s);

    QVERIFY(!edit.dateIsAutomatic());
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    // The user is told, and the date is left alone
    QCOMPARE(edit.result(now).errors, QList<Error> {Error::TakeoffTimeInFuture});

    type(edit, FlightEdit::Takeoff, u"2315"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    type(edit, FlightEdit::Takeoff, u"0815"_s);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
}


void tst_FlightEdit::dateOfAStoredFlightIsNotAutomatic()
{
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Takeoff, u"2300"_s);

    QCOMPARE(edit.text(FlightEdit::Date), u"2026-11-20"_s);
    QCOMPARE(edit.result(now).flight.startTime(), utc(2026, 11, 20, 23, 0));
}


void tst_FlightEdit::newFlightAroundMidnight()
{
    // The user logs a flight five minutes after midnight UTC. In a time
    // zone east of UTC that is in the morning.
    const QDateTime afterMidnight(QDate(2026, 12, 8), QTime(2, 5), QTimeZone::fromSecondsAheadOfUtc(2 * 3600));
    FlightEdit edit(FlightEdit::newFlight(u"EDTF"_s, u"EDTF"_s, QString()), afterMidnight);
    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-08"_s);

    edit.setText(FlightEdit::Takeoff, u"2340"_s, afterMidnight);
    edit.setText(FlightEdit::Landing, u"0002"_s, afterMidnight);
    const auto result = edit.result(afterMidnight);

    QCOMPARE(edit.text(FlightEdit::Date), u"2026-12-07"_s);
    QCOMPARE(result.flight.startTime(), utc(2026, 12, 7, 23, 40));
    QCOMPARE(result.flight.landingTime(), utc(2026, 12, 8, 0, 2));
    QCOMPARE(result.landing.dayOffset(), 1);
    QCOMPARE(result.errors, QList<Error>());
    QCOMPARE(result.warnings, QList<Warning>());
}


//
// Times that the editor cannot produce
//

void tst_FlightEdit::lateLandingStaysWhenAnotherFieldIsEdited()
{
    const auto flight = flightWithLateLanding();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Pilot, u"Dora"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.pilotName(), u"Dora"_s);
    QCOMPARE(result.flight.landingTime(), flight.landingTime());
    QCOMPARE(result.flight.onBlockTime(), flight.onBlockTime());
    QCOMPARE(result.flight.startTime(), flight.startTime());
}


void tst_FlightEdit::landingBeforeTakeoffStaysWhenAnotherFieldIsEdited()
{
    const auto flight = flightWithLandingBeforeTakeoff();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Comments, u"checked"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), flight.landingTime());
}


void tst_FlightEdit::distantBlockTimesStayWhenAnotherFieldIsEdited()
{
    const auto flight = flightWithDistantBlockTimes();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Arrival, u"EDFE"_s);
    type(edit, FlightEdit::Landings, u"3"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.startTime(), flight.startTime());
    QCOMPARE(result.flight.landingTime(), flight.landingTime());
    QCOMPARE(result.flight.offBlockTime(), flight.offBlockTime());
    QCOMPARE(result.flight.onBlockTime(), flight.onBlockTime());
}


void tst_FlightEdit::unusualTimeIsShownAsItIs()
{
    // The user sees what is stored: the day of the landing, and the warning
    const FlightEdit edit(flightWithLateLanding(), now);
    const auto result = edit.result(now);

    QCOMPARE(edit.text(FlightEdit::Landing), u"11:00"_s);
    QCOMPARE(result.landing.dayOffset(), 3);
    QCOMPARE(result.onBlock.dayOffset(), 3);
    QCOMPARE(result.warnings, QList<Warning> {Warning::LongFlight});
    QCOMPARE(result.errors, QList<Error>());
}


void tst_FlightEdit::unusualFlightIsUnchangedIfNothingIsEdited()
{
    // Opening the editor and pressing OK changes nothing
    for (const auto& flight : {flightWithLateLanding(), flightWithLandingBeforeTakeoff(), flightWithDistantBlockTimes()}) {
        const FlightEdit edit(flight, now);
        QCOMPARE(difference(edit.result(now).flight, flight), QString());
        QCOMPARE(edit.result(now).errors, QList<Error>());
    }

    // The user sees that the times are unusual
    const auto result = FlightEdit(flightWithDistantBlockTimes(), now).result(now);
    QCOMPARE(result.offBlock.dayOffset(), -2);
    QCOMPARE(result.onBlock.dayOffset(), 2);
    QCOMPARE(result.warnings, (QList<Warning> {Warning::LongTaxiOut, Warning::LongTaxiIn}));

    const auto backwards = FlightEdit(flightWithLandingBeforeTakeoff(), now).result(now);
    QCOMPARE(backwards.landing.dayOffset(), 0);
    QCOMPARE(backwards.landing.time(), utc(2026, 11, 9, 9, 0));
    QCOMPARE(backwards.warnings, QList<Warning> {Warning::LandingBeforeTakeoff});
}


void tst_FlightEdit::storedTimesInTheWrongOrder()
{
    // A flight whose four times are stored in reverse order
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTF"_s);
    flight.setOffBlockTime(utc(2026, 11, 9, 12, 0));
    flight.setStartTime(utc(2026, 11, 9, 11, 0));
    flight.setLandingTime(utc(2026, 11, 9, 10, 0));
    flight.setOnBlockTime(utc(2026, 11, 9, 9, 0));
    flight.setLandingCount(1);
    FlightEdit edit(flight, now);

    QCOMPARE(difference(edit.result(now).flight, flight), QString());
    QCOMPARE(edit.result(now).errors, QList<Error>());
    QCOMPARE(edit.result(now).warnings,
             (QList<Warning> {Warning::OffBlockAfterTakeoff, Warning::LandingBeforeTakeoff, Warning::OnBlockBeforeLanding}));

    // The user types the landing again: landing and on-block time are
    // placed, the off-block time stays
    type(edit, FlightEdit::Landing, u"1000"_s);
    QCOMPARE(edit.result(now).flight.landingTime(), utc(2026, 11, 10, 10, 0));
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 11, 9, 0));
    QCOMPARE(edit.result(now).flight.offBlockTime(), flight.offBlockTime());
    QCOMPARE(edit.result(now).warnings, (QList<Warning> {Warning::OffBlockAfterTakeoff, Warning::LongFlight, Warning::LongTaxiIn}));

    // Without landing time, the on-block time is compared with the takeoff
    flight.setLandingTime({});
    const FlightEdit noLanding(flight, now);
    QCOMPARE(noLanding.result(now).warnings, (QList<Warning> {Warning::OffBlockAfterTakeoff, Warning::OnBlockBeforeTakeoff}));

    // Times in the same minute are not in the wrong order, whatever their
    // seconds
    Flight sameMinute;
    sameMinute.setDepartureICAO(u"EDTF"_s);
    sameMinute.setArrivalICAO(u"EDTF"_s);
    sameMinute.setOffBlockTime(utc(2026, 11, 9, 10, 0, 50));
    sameMinute.setStartTime(utc(2026, 11, 9, 10, 0, 40));
    sameMinute.setLandingTime(utc(2026, 11, 9, 10, 0, 30));
    sameMinute.setOnBlockTime(utc(2026, 11, 9, 10, 0, 20));
    QCOMPARE(FlightEdit(sameMinute, now).result(now).warnings, QList<Warning>());
}


void tst_FlightEdit::retypedTimeIsPlacedAroundTheTakeoff()
{
    // This is how the user repairs the entry: clear the field and type the
    // time again, also if it is the same time of day
    const auto flight = flightWithLateLanding();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::Landing, u"1100"_s);
    type(edit, FlightEdit::OnBlock, u"1105"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 10, 11, 0));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 10, 11, 5));
    QCOMPARE(result.flight.startTime(), flight.startTime());
    QCOMPARE(result.warnings, QList<Warning>());
}


void tst_FlightEdit::touchedFieldStaysTouched()
{
    // The user types another time and then the old one again, without
    // clearing the field first. The field shows "11:00" at the start and at
    // the end.
    const auto flight = flightWithLateLanding();
    FlightEdit edit(flight, now);
    edit.setText(FlightEdit::Landing, u"11:0"_s, now);
    QCOMPARE(edit.result(now).errors, QList<Error> {Error::InvalidLandingTime});
    edit.setText(FlightEdit::Landing, u"11:00"_s, now);
    const auto result = edit.result(now);

    QCOMPARE(edit.text(FlightEdit::Landing), u"11:00"_s);
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 10, 11, 0));
    QCOMPARE(result.landing.dayOffset(), 0);
    QCOMPARE(result.errors, QList<Error>());

    // A picked date that is picked back
    FlightEdit other(flight, now);
    other.pickDate(u"2026-11-11"_s);
    other.pickDate(u"2026-11-10"_s);
    QCOMPARE(other.result(now).flight.landingTime(), utc(2026, 11, 10, 11, 0));
}


void tst_FlightEdit::restoredTextWithoutChangeIsNotTouched()
{
    // The dialog writes the texts that it shows back to the editor. Texts
    // that are the same as before touch nothing.
    const auto flight = flightWithLateLanding();
    FlightEdit edit(flight, now);
    for (const auto field : {FlightEdit::Departure, FlightEdit::Arrival, FlightEdit::OffBlock, FlightEdit::Takeoff, FlightEdit::Landing,
                             FlightEdit::OnBlock, FlightEdit::Pilot, FlightEdit::Callsign, FlightEdit::Comments, FlightEdit::Landings}) {
        edit.setText(field, edit.text(field), now);
    }
    edit.pickDate(edit.text(FlightEdit::Date));

    QCOMPARE(difference(edit.result(now).flight, flight), QString());
}


void tst_FlightEdit::changedTakeoffPlacesTheOtherTimes()
{
    FlightEdit edit(flightWithLateLanding(), now);
    type(edit, FlightEdit::Takeoff, u"1005"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.startTime(), utc(2026, 11, 10, 10, 5));
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 10, 11, 0));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 10, 11, 5));
}


void tst_FlightEdit::pickedDatePlacesTheOtherTimes()
{
    FlightEdit edit(flightWithLateLanding(), now);
    edit.pickDate(u"2026-11-11"_s);
    const auto result = edit.result(now);

    QCOMPARE(result.flight.startTime(), utc(2026, 11, 11, 10, 0));
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 11, 11, 0));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 11, 11, 5));
}


void tst_FlightEdit::changedLandingPlacesTheOnBlockTime()
{
    // An ordinary flight: the landing is moved behind the on-block time,
    // which the user does not touch. The on-block time is never before the
    // landing, so that it goes to the next day, and the user gets a warning.
    FlightEdit edit(ordinaryFlight(), now);
    type(edit, FlightEdit::Landing, u"1130"_s);
    auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 20, 11, 30));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 21, 11, 25));
    QCOMPARE(result.warnings, QList<Warning> {Warning::LongTaxiIn});

    // The landing of the unusual flight is typed again, and the on-block
    // time comes with it to the day of the takeoff
    FlightEdit unusual(flightWithLateLanding(), now);
    type(unusual, FlightEdit::Landing, u"1100"_s);
    result = unusual.result(now);

    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 10, 11, 0));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 10, 11, 5));
    QCOMPARE(result.warnings, QList<Warning>());
}


void tst_FlightEdit::retypedOnBlockFollowsTheStoredLanding()
{
    // The landing is not touched and stays three days after the takeoff.
    // The on-block time is typed again and is placed after that landing.
    const auto flight = flightWithLateLanding();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::OnBlock, u"1110"_s);
    auto result = edit.result(now);

    QCOMPARE(result.flight.landingTime(), flight.landingTime());
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 13, 11, 10));
    QCOMPARE(result.onBlock.dayOffset(), 3);

    // Earlier in the day than the landing: the day after the landing
    type(edit, FlightEdit::OnBlock, u"1030"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 14, 10, 30));

    // At the minute of the landing: the day of the landing. The landing
    // keeps its seconds.
    type(edit, FlightEdit::OnBlock, u"1100"_s);
    QCOMPARE(edit.result(now).flight.onBlockTime(), utc(2026, 11, 13, 11, 0));

    // The landing is before the takeoff, and the on-block time follows the
    // landing
    FlightEdit backwards(flightWithLandingBeforeTakeoff(), now);
    type(backwards, FlightEdit::OnBlock, u"0910"_s);
    result = backwards.result(now);
    QCOMPARE(result.flight.landingTime(), utc(2026, 11, 9, 9, 0));
    QCOMPARE(result.flight.onBlockTime(), utc(2026, 11, 9, 9, 10));
}


void tst_FlightEdit::retypedOffBlockLeavesTheOtherTimes()
{
    const auto flight = flightWithDistantBlockTimes();
    FlightEdit edit(flight, now);
    type(edit, FlightEdit::OffBlock, u"0900"_s);
    const auto result = edit.result(now);

    // The off-block time is placed on the day of the takeoff
    QCOMPARE(result.flight.offBlockTime(), utc(2026, 11, 8, 9, 0));
    QCOMPARE(result.flight.startTime(), flight.startTime());
    QCOMPARE(result.flight.landingTime(), flight.landingTime());
    QCOMPARE(result.flight.onBlockTime(), flight.onBlockTime());
    QCOMPARE(result.warnings, QList<Warning> {Warning::LongTaxiIn});
}


QTEST_GUILESS_MAIN(tst_FlightEdit)
#include "tst_FlightEdit.moc"
