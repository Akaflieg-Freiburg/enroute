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

#include <QHash>
#include <QTest>
#include <QTimeZone>

#include "flightlog/FlightLogExportForeFlight.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;
using Flightlog::FlightLogExportForeFlight;

/* Tests for FlightLogExportForeFlight
 *
 * The class under test writes the flight log as a CSV file for the logbook
 * import of ForeFlight. It needs nothing but Flight, of which these tests use
 * only what is defined in the header.
 *
 * The tests read the file with a CSV reader of their own and look at the
 * columns by name.
 */

namespace {

using Row = QHash<QString, QString>;

// A time on 6 December 2026, UTC
auto at(int hour, int minute, int second = 0) -> QDateTime
{
    return {QDate(2026, 12, 6), QTime(hour, minute, second), QTimeZone::UTC};
}

// A flight with takeoff and landing
auto flightFromTo(const QDateTime& takeoff, const QDateTime& landing) -> Flight
{
    Flight flight;
    flight.setDepartureICAO(u"EDTF"_s);
    flight.setArrivalICAO(u"EDTL"_s);
    flight.setStartTime(takeoff);
    flight.setLandingTime(landing);
    flight.setAircraftCallsign(u"D-EULL"_s);
    return flight;
}

// The records of a CSV file, each with its fields. Fields are separated by
// commas and records by CR LF. A field in double quotes may hold commas, line
// breaks, and quotes, which are doubled. An empty line is a record with one
// empty field.
auto records(const QByteArray& csv) -> QList<QStringList>
{
    const auto text = QString::fromUtf8(csv);
    QList<QStringList> result;
    QStringList record;
    QString field;
    bool quoted = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const auto c = text.at(i);
        const auto next = i + 1 < text.size() ? text.at(i + 1) : QChar();
        if (quoted) {
            if (c != u'"') {
                field += c;
            } else if (next == u'"') {
                field += c;
                ++i;
            } else {
                quoted = false;
            }
        } else if (c == u'"') {
            quoted = true;
        } else if (c == u',') {
            record << field;
            field.clear();
        } else if (c == u'\r' && next == u'\n') {
            record << field;
            result << record;
            field.clear();
            record.clear();
            ++i;
        } else {
            field += c;
        }
    }
    if (!field.isEmpty() || !record.isEmpty()) {
        // Text after the last line end
        record << field;
        result << record;
    }
    return result;
}

// The rows of one of the two tables of the file, "Aircraft Table" or "Flights
// Table", each with its fields by column name. A table is the record with its
// name, a record with the types of the columns, a record with the names of
// the columns, and then the rows, up to an empty line or the end of the file.
// A row whose number of fields is not the number of columns ends up empty.
auto table(const QByteArray& csv, const QString& name) -> QList<Row>
{
    const auto all = records(csv);
    const auto start = all.indexOf(QStringList {name});
    if (start < 0 || start + 2 >= all.size()) {
        return {};
    }
    const auto& columns = all.at(start + 2);

    QList<Row> result;
    for (auto i = start + 3; i < all.size() && all.at(i) != QStringList {QString()}; ++i) {
        Row row;
        if (all.at(i).size() == columns.size()) {
            for (qsizetype j = 0; j < columns.size(); ++j) {
                row.insert(columns.at(j), all.at(i).at(j));
            }
        }
        result << row;
    }
    return result;
}

// The row of a flight that is exported alone
auto rowOf(const Flight& flight) -> Row
{
    return table(FlightLogExportForeFlight::toCSV({flight}), u"Flights Table"_s).value(0);
}

// Minute of the day of a time in the form "HH:MM", or -1
auto minuteOfDay(const QString& text) -> int
{
    const auto time = QTime::fromString(text, u"HH:mm"_s);
    return time.isValid() ? time.hour() * 60 + time.minute() : -1;
}

} // namespace


class tst_FlightLogExportForeFlight : public QObject
{
    Q_OBJECT

private slots:
    void noFlightsNoFile();
    void structureOfTheFile();
    void headerRowsAreThoseOfTheTemplate();
    void everyRowHasAllColumns();
    void fieldsOfAFlight();
    void fieldsOfAFlightWithNothingButATakeoff();
    void totalTime_data();
    void totalTime();
    void totalTimeAgreesWithTimeOffAndTimeOn();
    void totalTimeIsReadBackToTheMinute();
    void totalTimeFromBlockTimes_data();
    void totalTimeFromBlockTimes();
    void totalTimeAgreesWithTimeOutAndTimeIn();
    void timesAndDateAreUtc();
    void aFlightOverMidnight();
    void blockTimes();
    void landings();
    void textWithCommasQuotesAndLineBreaks();
    void lettersOutsideAscii();
    void aircraftTableHasEveryAircraftOnce();
    void aircraftIdsAreUpperCaseInBothTables();
    void pilot_data();
    void pilot();
    void flightsKeepTheirOrder();
};


void tst_FlightLogExportForeFlight::noFlightsNoFile()
{
    QVERIFY(FlightLogExportForeFlight::toCSV({}).isEmpty());
}


void tst_FlightLogExportForeFlight::structureOfTheFile()
{
    auto second = flightFromTo(at(12, 0), at(12, 30));
    second.setAircraftCallsign(u"D-KEBE"_s);
    const auto csv = FlightLogExportForeFlight::toCSV({flightFromTo(at(10, 0), at(10, 25)), second});
    const auto all = records(csv);

    // Magic row, empty line, aircraft table with two aircraft, empty line,
    // flights table with two flights
    QCOMPARE(all.size(), 13);
    QCOMPARE(all.at(0), QStringList {u"ForeFlight Logbook Import"_s});
    QCOMPARE(all.at(1), QStringList {QString()});
    QCOMPARE(all.at(2), QStringList {u"Aircraft Table"_s});
    QCOMPARE(all.at(5).first(), u"D-EULL"_s);
    QCOMPARE(all.at(6).first(), u"D-KEBE"_s);
    QCOMPARE(all.at(7), QStringList {QString()});
    QCOMPARE(all.at(8), QStringList {u"Flights Table"_s});
    QCOMPARE(all.at(11).first(), u"2026-12-06"_s);
    QCOMPARE(all.at(12).first(), u"2026-12-06"_s);

    // Every line ends with CR LF, and the file ends with a line end
    QCOMPARE(csv.count("\r\n"), 13);
    QCOMPARE(csv.count('\n'), 13);
    QCOMPARE(csv.count('\r'), 13);
    QVERIFY(csv.endsWith("\r\n"));
}


void tst_FlightLogExportForeFlight::headerRowsAreThoseOfTheTemplate()
{
    // The rows with the types and the names of the columns, as they are in
    // the template that ForeFlight offers for download. Its notes say that
    // they must not be changed. The template has seven more columns at the
    // end of the flights table, which are examples of custom fields; the
    // export does not have them. In the type of the column "IFR" the template
    // has "Decimal or HH:MM T14:AL25", which is left from editing it.
    const auto all = records(FlightLogExportForeFlight::toCSV({flightFromTo(at(10, 0), at(10, 25))}));
    QCOMPARE(all.size(), 11);

    QCOMPARE(all.at(3).join(u','), u"Text,Text,Text,YYYY,Text,Text,Text,Text,Text,Boolean,Boolean,Boolean,Boolean"_s);
    QCOMPARE(all.at(4).join(u','), u"AircraftID,EquipmentType,TypeCode,Year,Make,Model,GearType,EngineType,Category/Class,"
                                   "Complex,High Performance,Pressurized,TAA"_s);
    QCOMPARE(all.at(8).join(u','), u"Date,Text,Text,Text,Text,HH:MM,HH:MM,HH:MM,HH:MM,HH:MM,HH:MM,"
                                   "Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
                                   "Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
                                   "Decimal or HH:MM,Number,Decimal,Number,Number,Number,Number,Number,"
                                   "Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
                                   "Decimal,Decimal,Decimal,Decimal,Number,"
                                   "Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,"
                                   "Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Text,Text,"
                                   "Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,"
                                   "Text,Boolean,Boolean,Boolean,Boolean,Boolean"_s);
    QCOMPARE(all.at(9).join(u','), u"Date,AircraftID,From,To,Route,TimeOut,TimeOff,TimeOn,TimeIn,OnDuty,OffDuty,"
                                   "TotalTime,PIC,SIC,Night,Solo,CrossCountry,PICUS,MultiPilot,IFR,Examiner,NVG,NVGOps,"
                                   "Distance,DayTakeoffs,DayLandingsFullStop,NightTakeoffs,NightLandingsFullStop,AllLandings,"
                                   "ActualInstrument,SimulatedInstrument,GroundTraining,GroundTrainingGiven,"
                                   "HobbsStart,HobbsEnd,TachStart,TachEnd,Holds,"
                                   "Approach1,Approach2,Approach3,Approach4,Approach5,Approach6,"
                                   "DualGiven,DualReceived,SimulatedFlight,InstructorName,InstructorComments,"
                                   "Person1,Person2,Person3,Person4,Person5,Person6,"
                                   "PilotComments,Flight Review,IPC,Checkride,FAA 61.58,NVG Proficiency"_s);
}


void tst_FlightLogExportForeFlight::everyRowHasAllColumns()
{
    auto full = flightFromTo(at(10, 0), at(10, 25));
    full.setOffBlockTime(at(9, 50));
    full.setOnBlockTime(at(10, 30));
    full.setPilotName(u"Test Pilot"_s);
    full.setComments(u"A comment, with a comma"_s);
    full.setLandingCount(3);
    const auto all = records(FlightLogExportForeFlight::toCSV({full, Flight()}));
    QCOMPARE(all.size(), 12);

    // Aircraft table: types, names, one aircraft. The flight without
    // callsign has no aircraft.
    for (auto i = 3; i <= 5; ++i) {
        QCOMPARE(all.at(i).size(), 13);
    }

    // Flights table: types, names, two flights
    for (auto i = 8; i <= 11; ++i) {
        QCOMPARE(all.at(i).size(), 61);
    }
}


void tst_FlightLogExportForeFlight::fieldsOfAFlight()
{
    auto flight = flightFromTo(at(10, 0), at(10, 25));
    flight.setOffBlockTime(at(9, 50));
    flight.setOnBlockTime(at(10, 30));
    flight.setPilotName(u"Test Pilot"_s);
    flight.setComments(u"A comment"_s);
    flight.setLandingCount(2);
    const auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);

    const Row expected {
        {u"Date"_s, u"2026-12-06"_s},
        {u"AircraftID"_s, u"D-EULL"_s},
        {u"From"_s, u"EDTF"_s},
        {u"To"_s, u"EDTL"_s},
        {u"TimeOut"_s, u"09:50"_s},
        {u"TimeOff"_s, u"10:00"_s},
        {u"TimeOn"_s, u"10:25"_s},
        {u"TimeIn"_s, u"10:30"_s},
        // Block time, 09:50 to 10:30
        {u"TotalTime"_s, u"0.67"_s},
        {u"AllLandings"_s, u"2"_s},
        {u"Person1"_s, u"Test Pilot;PIC;"_s},
        {u"PilotComments"_s, u"A comment"_s},
    };
    for (auto it = row.cbegin(); it != row.cend(); ++it) {
        // Every other column is empty
        QVERIFY2(it.value() == expected.value(it.key()), qPrintable(u"%1: %2"_s.arg(it.key(), it.value())));
    }
}


void tst_FlightLogExportForeFlight::fieldsOfAFlightWithNothingButATakeoff()
{
    // A flight in progress, as the automatic detection stores it
    Flight flight;
    flight.setStartTime(at(10, 0));
    const auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);

    for (auto it = row.cbegin(); it != row.cend(); ++it) {
        const auto expected = it.key() == u"Date" ? u"2026-12-06"_s : it.key() == u"TimeOff" ? u"10:00"_s : QString();
        QVERIFY2(it.value() == expected, qPrintable(u"%1: %2"_s.arg(it.key(), it.value())));
    }
}


void tst_FlightLogExportForeFlight::totalTime_data()
{
    QTest::addColumn<QDateTime>("takeoff");
    QTest::addColumn<QDateTime>("landing");
    QTest::addColumn<QString>("expected");

    // Decimal hours with two decimals. A hundredth of an hour is 36 seconds,
    // so that every number of minutes has a value of its own.
    QTest::newRow("1 minute") << at(10, 0) << at(10, 1) << u"0.02"_s;
    QTest::newRow("2 minutes") << at(10, 0) << at(10, 2) << u"0.03"_s;
    QTest::newRow("3 minutes") << at(10, 0) << at(10, 3) << u"0.05"_s;
    QTest::newRow("6 minutes") << at(10, 0) << at(10, 6) << u"0.10"_s;
    QTest::newRow("9 minutes") << at(10, 0) << at(10, 9) << u"0.15"_s;
    QTest::newRow("25 minutes") << at(10, 0) << at(10, 25) << u"0.42"_s;
    QTest::newRow("30 minutes") << at(10, 0) << at(10, 30) << u"0.50"_s;
    QTest::newRow("59 minutes") << at(10, 0) << at(10, 59) << u"0.98"_s;
    QTest::newRow("1 hour") << at(10, 0) << at(11, 0) << u"1.00"_s;
    QTest::newRow("1 hour 17") << at(10, 0) << at(11, 17) << u"1.28"_s;
    QTest::newRow("2 hours 30") << at(10, 0) << at(12, 30) << u"2.50"_s;
    QTest::newRow("10 hours 3") << at(10, 0) << at(20, 3) << u"10.05"_s;
    QTest::newRow("over midnight") << at(23, 50) << at(23, 50).addSecs(45 * 60) << u"0.75"_s;
    QTest::newRow("26 hours") << at(10, 0) << at(10, 0).addSecs(26 * 3600) << u"26.00"_s;

    // The file gives takeoff and landing to the minute, without the seconds.
    // The total time is the time between the two as the file gives them.
    QTest::newRow("seconds, 80 s over two minutes") << at(10, 0, 50) << at(10, 2, 10) << u"0.03"_s;
    QTest::newRow("seconds, 119 s in one minute") << at(10, 0, 0) << at(10, 1, 59) << u"0.02"_s;
    QTest::newRow("seconds, 61 s over one minute") << at(10, 0, 59) << at(10, 2, 0) << u"0.03"_s;
    QTest::newRow("seconds, within one minute") << at(10, 0, 10) << at(10, 0, 50) << u"0.00"_s;

    // No total time without both times, and none if they are in the wrong
    // order or the same
    QTest::newRow("no landing") << at(10, 0) << QDateTime() << QString();
    QTest::newRow("no takeoff") << QDateTime() << at(10, 0) << QString();
    QTest::newRow("neither") << QDateTime() << QDateTime() << QString();
    QTest::newRow("landing before takeoff") << at(10, 30) << at(10, 0) << QString();
    QTest::newRow("landing at takeoff") << at(10, 0) << at(10, 0) << QString();

    // Times in another time zone
    const auto zone = QTimeZone::fromSecondsAheadOfUtc(2 * 3600);
    QTest::newRow("local times") << QDateTime(QDate(2026, 6, 1), QTime(12, 0), zone) << QDateTime(QDate(2026, 6, 1), QTime(13, 30), zone)
                                 << u"1.50"_s;
    QTest::newRow("local and UTC") << QDateTime(QDate(2026, 12, 6), QTime(12, 0), zone) << at(10, 45) << u"0.75"_s;

    // A flight from a paper logbook, before 1970
    QTest::newRow("1965") << QDateTime(QDate(1965, 5, 1), QTime(10, 0, 50), QTimeZone::UTC)
                          << QDateTime(QDate(1965, 5, 1), QTime(10, 2, 10), QTimeZone::UTC) << u"0.03"_s;
}


void tst_FlightLogExportForeFlight::totalTime()
{
    QFETCH(QDateTime, takeoff);
    QFETCH(QDateTime, landing);
    QFETCH(QString, expected);

    const auto row = rowOf(flightFromTo(takeoff, landing));
    QCOMPARE(row.size(), 61);
    QCOMPARE(row.value(u"TotalTime"_s), expected);
}


void tst_FlightLogExportForeFlight::totalTimeAgreesWithTimeOffAndTimeOn()
{
    // A flight without block times. ForeFlight can compute the total time
    // from the columns TimeOff and TimeOn. It then gets what the column
    // TotalTime says, to the minute, whatever the seconds of takeoff and
    // landing are.
    for (auto takeoffSecond : {0, 1, 29, 30, 59}) {
        for (auto landingSecond : {0, 1, 29, 30, 59}) {
            for (auto minutes = 1; minutes <= 300; ++minutes) {
                const auto takeoff = at(10, 0, takeoffSecond);
                const auto landing = at(10, 0, landingSecond).addSecs(minutes * 60);
                const auto row = rowOf(flightFromTo(takeoff, landing));

                const auto off = minuteOfDay(row.value(u"TimeOff"_s));
                const auto on = minuteOfDay(row.value(u"TimeOn"_s));
                QVERIFY(off >= 0);
                QVERIFY(on >= 0);
                const auto minutesInFile = (on - off + 24 * 60) % (24 * 60);

                auto ok = false;
                const auto hours = row.value(u"TotalTime"_s).toDouble(&ok);
                QVERIFY(ok);
                if (qRound(hours * 60.0) != minutesInFile) {
                    QFAIL(qPrintable(u"%1 to %2: TimeOff %3, TimeOn %4, TotalTime %5"_s.arg(takeoff.toString(Qt::ISODate),
                                                                                         landing.toString(Qt::ISODate),
                                                                                         row.value(u"TimeOff"_s),
                                                                                         row.value(u"TimeOn"_s),
                                                                                         row.value(u"TotalTime"_s))));
                }
            }
        }
    }
}


void tst_FlightLogExportForeFlight::totalTimeIsReadBackToTheMinute()
{
    // Every duration of whole minutes, up to 24 hours, is written so that a
    // reader gets the same number of minutes back, and with at most two
    // decimals.
    for (auto minutes = 1; minutes <= 24 * 60; ++minutes) {
        const auto text = rowOf(flightFromTo(at(0, 0), at(0, 0).addSecs(minutes * 60))).value(u"TotalTime"_s);

        auto ok = false;
        const auto hours = text.toDouble(&ok);
        QVERIFY2(ok, qPrintable(text));
        QVERIFY2(qRound(hours * 60.0) == minutes, qPrintable(u"%1 minutes: %2"_s.arg(minutes).arg(text)));

        const auto dot = text.indexOf(u'.');
        QVERIFY2(dot > 0 && text.size() - dot - 1 == 2, qPrintable(text));
        QVERIFY2(!text.contains(u','), qPrintable(text));
    }
}


void tst_FlightLogExportForeFlight::totalTimeFromBlockTimes_data()
{
    QTest::addColumn<QDateTime>("offBlock");
    QTest::addColumn<QDateTime>("onBlock");
    QTest::addColumn<QDateTime>("takeoff");
    QTest::addColumn<QDateTime>("landing");
    QTest::addColumn<QString>("expected");

    // Block time if the flight has an off-block and a later on-block time
    QTest::newRow("block time") << at(9, 50) << at(10, 40) << at(10, 0) << at(10, 30) << u"0.83"_s;
    QTest::newRow("block time, no takeoff or landing") << at(9, 50) << at(10, 40) << QDateTime() << QDateTime() << u"0.83"_s;
    QTest::newRow("block time over midnight") << at(23, 40) << at(23, 40).addSecs(80 * 60) << at(23, 50) << at(23, 50).addSecs(60 * 60)
                                              << u"1.33"_s;
    QTest::newRow("block time, seconds") << at(9, 50, 50) << at(9, 52, 10) << QDateTime() << QDateTime() << u"0.03"_s;
    QTest::newRow("block time within one minute") << at(9, 50, 10) << at(9, 50, 50) << at(10, 0) << at(10, 30) << u"0.00"_s;

    // Otherwise the time from takeoff to landing
    QTest::newRow("no off-block") << QDateTime() << at(10, 40) << at(10, 0) << at(10, 30) << u"0.50"_s;
    QTest::newRow("no on-block") << at(9, 50) << QDateTime() << at(10, 0) << at(10, 30) << u"0.50"_s;
    QTest::newRow("on-block before off-block") << at(10, 40) << at(9, 50) << at(10, 0) << at(10, 30) << u"0.50"_s;
    QTest::newRow("on-block at off-block") << at(9, 50) << at(9, 50) << at(10, 0) << at(10, 30) << u"0.50"_s;

    // Neither
    QTest::newRow("only off-block") << at(9, 50) << QDateTime() << QDateTime() << QDateTime() << QString();
    QTest::newRow("wrong order, no landing") << at(10, 40) << at(9, 50) << at(10, 0) << QDateTime() << QString();
}


void tst_FlightLogExportForeFlight::totalTimeFromBlockTimes()
{
    QFETCH(QDateTime, offBlock);
    QFETCH(QDateTime, onBlock);
    QFETCH(QDateTime, takeoff);
    QFETCH(QDateTime, landing);
    QFETCH(QString, expected);

    auto flight = flightFromTo(takeoff, landing);
    flight.setOffBlockTime(offBlock);
    flight.setOnBlockTime(onBlock);
    const auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);
    QCOMPARE(row.value(u"TotalTime"_s), expected);
}


void tst_FlightLogExportForeFlight::totalTimeAgreesWithTimeOutAndTimeIn()
{
    // With block times, the total time is what TimeOut and TimeIn say, to
    // the minute, whatever their seconds are
    for (auto outSecond : {0, 1, 30, 59}) {
        for (auto inSecond : {0, 1, 30, 59}) {
            for (auto minutes = 1; minutes <= 300; ++minutes) {
                auto flight = flightFromTo(at(10, 5), at(10, 6));
                flight.setOffBlockTime(at(10, 0, outSecond));
                flight.setOnBlockTime(at(10, 0, inSecond).addSecs(minutes * 60));
                const auto row = rowOf(flight);

                const auto out = minuteOfDay(row.value(u"TimeOut"_s));
                const auto in = minuteOfDay(row.value(u"TimeIn"_s));
                QVERIFY(out >= 0);
                QVERIFY(in >= 0);
                const auto minutesInFile = (in - out + 24 * 60) % (24 * 60);

                auto ok = false;
                const auto hours = row.value(u"TotalTime"_s).toDouble(&ok);
                QVERIFY(ok);
                if (qRound(hours * 60.0) != minutesInFile) {
                    QFAIL(qPrintable(u"%1 to %2: TimeOut %3, TimeIn %4, TotalTime %5"_s.arg(flight.offBlockTime().toString(Qt::ISODate),
                                                                                       flight.onBlockTime().toString(Qt::ISODate),
                                                                                       row.value(u"TimeOut"_s),
                                                                                       row.value(u"TimeIn"_s),
                                                                                       row.value(u"TotalTime"_s))));
                }
            }
        }
    }
}


void tst_FlightLogExportForeFlight::timesAndDateAreUtc()
{
    // 6 June 2026, 01:30 and 02:10 in a zone two hours ahead of UTC: the
    // flight is on 5 June in UTC
    const auto zone = QTimeZone::fromSecondsAheadOfUtc(2 * 3600);
    auto flight = flightFromTo(QDateTime(QDate(2026, 6, 6), QTime(1, 30), zone), QDateTime(QDate(2026, 6, 6), QTime(2, 10), zone));
    flight.setOffBlockTime(QDateTime(QDate(2026, 6, 6), QTime(1, 20), zone));
    flight.setOnBlockTime(QDateTime(QDate(2026, 6, 6), QTime(2, 15), zone));

    const auto row = rowOf(flight);
    QCOMPARE(row.value(u"Date"_s), u"2026-06-05"_s);
    QCOMPARE(row.value(u"TimeOut"_s), u"23:20"_s);
    QCOMPARE(row.value(u"TimeOff"_s), u"23:30"_s);
    QCOMPARE(row.value(u"TimeOn"_s), u"00:10"_s);
    QCOMPARE(row.value(u"TimeIn"_s), u"00:15"_s);
    QCOMPARE(row.value(u"TotalTime"_s), u"0.92"_s);
}


void tst_FlightLogExportForeFlight::aFlightOverMidnight()
{
    // The date is the one of the takeoff
    const auto row = rowOf(flightFromTo(at(23, 50), at(23, 50).addSecs(45 * 60)));
    QCOMPARE(row.value(u"Date"_s), u"2026-12-06"_s);
    QCOMPARE(row.value(u"TimeOff"_s), u"23:50"_s);
    QCOMPARE(row.value(u"TimeOn"_s), u"00:35"_s);
    QCOMPARE(row.value(u"TotalTime"_s), u"0.75"_s);
}


void tst_FlightLogExportForeFlight::blockTimes()
{
    // Without block times the columns are empty
    auto flight = flightFromTo(at(10, 0), at(10, 25));
    auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);
    QCOMPARE(row.value(u"TimeOut"_s), QString());
    QCOMPARE(row.value(u"TimeIn"_s), QString());

    // The total time is then the time from takeoff to landing
    QCOMPARE(row.value(u"TotalTime"_s), u"0.42"_s);

    // With block times, it is the block time
    flight.setOffBlockTime(at(9, 40, 30));
    flight.setOnBlockTime(at(10, 31, 30));
    row = rowOf(flight);
    QCOMPARE(row.value(u"TimeOut"_s), u"09:40"_s);
    QCOMPARE(row.value(u"TimeOff"_s), u"10:00"_s);
    QCOMPARE(row.value(u"TimeOn"_s), u"10:25"_s);
    QCOMPARE(row.value(u"TimeIn"_s), u"10:31"_s);
    QCOMPARE(row.value(u"TotalTime"_s), u"0.85"_s);
}


void tst_FlightLogExportForeFlight::landings()
{
    auto flight = flightFromTo(at(10, 0), at(10, 25));
    QCOMPARE(flight.landingCount(), 0);
    auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);
    QCOMPARE(row.value(u"AllLandings"_s), QString());

    flight.setLandingCount(1);
    QCOMPARE(rowOf(flight).value(u"AllLandings"_s), u"1"_s);

    flight.setLandingCount(12);
    row = rowOf(flight);
    QCOMPARE(row.value(u"AllLandings"_s), u"12"_s);

    // The landings are not split by day and night
    QCOMPARE(row.value(u"DayLandingsFullStop"_s), QString());
    QCOMPARE(row.value(u"NightLandingsFullStop"_s), QString());
}


void tst_FlightLogExportForeFlight::textWithCommasQuotesAndLineBreaks()
{
    const auto comment = u"Wind 240/15, gusts 25.\r\nInstructor said \"nice landing\",\nthen left."_s;
    auto flight = flightFromTo(at(10, 0), at(10, 25));
    flight.setComments(comment);
    flight.setPilotName(u"Pilot, Test \"TP\""_s);
    flight.setAircraftCallsign(u"D-EULL, \"Lima\""_s);
    auto other = flightFromTo(at(12, 0), at(12, 30));
    other.setComments(u"\""_s);

    const auto csv = FlightLogExportForeFlight::toCSV({flight, other});
    const auto flights = table(csv, u"Flights Table"_s);
    QCOMPARE(flights.size(), 2);
    QCOMPARE(flights.at(0).size(), 61);
    QCOMPARE(flights.at(0).value(u"PilotComments"_s), comment);
    QCOMPARE(flights.at(0).value(u"Person1"_s), u"Pilot, Test \"TP\";PIC;"_s);
    QCOMPARE(flights.at(0).value(u"AircraftID"_s), u"D-EULL, \"LIMA\""_s);
    QCOMPARE(flights.at(0).value(u"TotalTime"_s), u"0.42"_s);
    QCOMPARE(flights.at(1).size(), 61);
    QCOMPARE(flights.at(1).value(u"PilotComments"_s), u"\""_s);

    const auto aircraft = table(csv, u"Aircraft Table"_s);
    QCOMPARE(aircraft.size(), 2);
    QCOMPARE(aircraft.at(0).size(), 13);
    QCOMPARE(aircraft.at(0).value(u"AircraftID"_s), u"D-EULL, \"LIMA\""_s);
    QCOMPARE(aircraft.at(1).value(u"AircraftID"_s), u"D-EULL"_s);

    // The bytes of a quoted field
    QVERIFY(csv.contains(",\"Pilot, Test \"\"TP\"\";PIC;\","));
}


void tst_FlightLogExportForeFlight::lettersOutsideAscii()
{
    auto flight = flightFromTo(at(10, 0), at(10, 25));
    flight.setPilotName(u"Jürgen Müller-Șerban"_s);
    flight.setComments(u"Über den Schwarzwald ✈ 😀"_s);

    const auto csv = FlightLogExportForeFlight::toCSV({flight});
    const auto row = table(csv, u"Flights Table"_s).value(0);
    QCOMPARE(row.value(u"Person1"_s), u"Jürgen Müller-Șerban;PIC;"_s);
    QCOMPARE(row.value(u"PilotComments"_s), u"Über den Schwarzwald ✈ 😀"_s);

    // UTF-8, without byte order mark
    QVERIFY(csv.contains(u"Jürgen Müller-Șerban"_s.toUtf8()));
    QVERIFY(csv.startsWith("ForeFlight Logbook Import\r\n"));
}


void tst_FlightLogExportForeFlight::aircraftTableHasEveryAircraftOnce()
{
    auto first = flightFromTo(at(8, 0), at(8, 30));
    auto second = flightFromTo(at(9, 0), at(9, 30));
    second.setAircraftCallsign(u"D-KEBE"_s);
    auto third = flightFromTo(at(10, 0), at(10, 30));
    auto fourth = flightFromTo(at(11, 0), at(11, 30));
    fourth.setAircraftCallsign(QString());
    auto fifth = flightFromTo(at(12, 0), at(12, 30));
    fifth.setAircraftCallsign(u"D-KEBE"_s);

    const auto csv = FlightLogExportForeFlight::toCSV({first, second, third, fourth, fifth});
    const auto aircraft = table(csv, u"Aircraft Table"_s);
    QCOMPARE(aircraft.size(), 2);
    QCOMPARE(aircraft.at(0).size(), 13);
    QCOMPARE(aircraft.at(0).value(u"AircraftID"_s), u"D-EULL"_s);
    QCOMPARE(aircraft.at(1).value(u"AircraftID"_s), u"D-KEBE"_s);

    // ForeFlight wants a kind of equipment for every aircraft. Nothing else
    // is known about it.
    for (const auto& row : aircraft) {
        for (auto it = row.cbegin(); it != row.cend(); ++it) {
            if (it.key() == u"AircraftID") {
                continue;
            }
            QCOMPARE(it.value(), it.key() == u"EquipmentType" ? u"aircraft"_s : QString());
        }
    }

    // Every aircraft of the flights table is in the aircraft table, and the
    // flight without callsign names none
    const auto flights = table(csv, u"Flights Table"_s);
    QCOMPARE(flights.size(), 5);
    QStringList ids;
    for (const auto& row : aircraft) {
        ids << row.value(u"AircraftID"_s);
    }
    for (const auto& row : flights) {
        const auto id = row.value(u"AircraftID"_s);
        QVERIFY2(id.isEmpty() || ids.contains(id), qPrintable(id));
    }
    QCOMPARE(flights.at(3).value(u"AircraftID"_s), QString());
}


void tst_FlightLogExportForeFlight::aircraftIdsAreUpperCaseInBothTables()
{
    // One aircraft, typed in three ways
    auto first = flightFromTo(at(8, 0), at(8, 30));
    first.setAircraftCallsign(u"d-eull"_s);
    auto second = flightFromTo(at(9, 0), at(9, 30));
    second.setAircraftCallsign(u"D-EULL"_s);
    auto third = flightFromTo(at(10, 0), at(10, 30));
    third.setAircraftCallsign(u" D-Eull "_s);
    // A callsign of spaces is no callsign
    auto fourth = flightFromTo(at(11, 0), at(11, 30));
    fourth.setAircraftCallsign(u"  "_s);
    // Letters outside ASCII
    auto fifth = flightFromTo(at(12, 0), at(12, 30));
    fifth.setAircraftCallsign(u"oe-äbc"_s);

    const auto csv = FlightLogExportForeFlight::toCSV({first, second, third, fourth, fifth});
    const auto aircraft = table(csv, u"Aircraft Table"_s);
    QCOMPARE(aircraft.size(), 2);
    QCOMPARE(aircraft.at(0).value(u"AircraftID"_s), u"D-EULL"_s);
    QCOMPARE(aircraft.at(1).value(u"AircraftID"_s), u"OE-ÄBC"_s);

    const auto flights = table(csv, u"Flights Table"_s);
    QCOMPARE(flights.size(), 5);
    QCOMPARE(flights.at(0).value(u"AircraftID"_s), u"D-EULL"_s);
    QCOMPARE(flights.at(1).value(u"AircraftID"_s), u"D-EULL"_s);
    QCOMPARE(flights.at(2).value(u"AircraftID"_s), u"D-EULL"_s);
    QCOMPARE(flights.at(3).value(u"AircraftID"_s), QString());
    QCOMPARE(flights.at(4).value(u"AircraftID"_s), u"OE-ÄBC"_s);
}


void tst_FlightLogExportForeFlight::pilot_data()
{
    QTest::addColumn<QString>("name");
    QTest::addColumn<QString>("expected");

    // The packed format "name;role;email;phone" of the template, as in its
    // sample "Bob Smith;PIC;"
    QTest::newRow("name") << u"Test Pilot"_s << u"Test Pilot;PIC;"_s;
    QTest::newRow("surrounding spaces") << u"  Test Pilot "_s << u"Test Pilot;PIC;"_s;
    QTest::newRow("semicolons") << u"Pilot; Test;"_s << u"Pilot, Test,;PIC;"_s;
    QTest::newRow("empty") << QString() << QString();
    QTest::newRow("spaces") << u"   "_s << QString();
}


void tst_FlightLogExportForeFlight::pilot()
{
    QFETCH(QString, name);
    QFETCH(QString, expected);

    auto flight = flightFromTo(at(10, 0), at(10, 25));
    flight.setPilotName(name);
    const auto row = rowOf(flight);
    QCOMPARE(row.size(), 61);
    QCOMPARE(row.value(u"Person1"_s), expected);
    for (const auto* column : {"Person2", "Person3", "Person4", "Person5", "Person6"}) {
        QCOMPARE(row.value(QString::fromLatin1(column)), QString());
    }
}


void tst_FlightLogExportForeFlight::flightsKeepTheirOrder()
{
    QList<Flight> flights;
    for (auto hour : {14, 8, 20, 11}) {
        flights << flightFromTo(at(hour, 0), at(hour, 30));
    }
    const auto rows = table(FlightLogExportForeFlight::toCSV(flights), u"Flights Table"_s);
    QCOMPARE(rows.size(), 4);
    QCOMPARE(rows.at(0).value(u"TimeOff"_s), u"14:00"_s);
    QCOMPARE(rows.at(1).value(u"TimeOff"_s), u"08:00"_s);
    QCOMPARE(rows.at(2).value(u"TimeOff"_s), u"20:00"_s);
    QCOMPARE(rows.at(3).value(u"TimeOff"_s), u"11:00"_s);
}


QTEST_GUILESS_MAIN(tst_FlightLogExportForeFlight)
#include "tst_FlightLogExportForeFlight.moc"
