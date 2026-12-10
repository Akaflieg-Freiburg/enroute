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

#include "flightlog/Flight.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;

/* Tests for Flight
 *
 * Flight.cpp is not compiled here: it needs Navigation::Aircraft, and with it
 * the app. These tests cover what the header defines.
 */

class tst_Flight : public QObject
{
    Q_OBJECT

private slots:
    // timeSummary(): the line with date and times in the list of flights
    void timeSummary_data();
    void timeSummary();
};


void tst_Flight::timeSummary_data()
{
    QTest::addColumn<QDateTime>("takeoff");
    QTest::addColumn<QDateTime>("landing");
    QTest::addColumn<QString>("expected");

    auto utc = [](int year, int month, int day, int hour, int minute, int second = 0, int msec = 0) {
        return QDateTime({year, month, day}, {hour, minute, second, msec}, QTimeZone::UTC);
    };
    auto zone = [](int hoursAheadOfUtc, int year, int month, int day, int hour, int minute) {
        return QDateTime({year, month, day}, {hour, minute}, QTimeZone::fromSecondsAheadOfUtc(hoursAheadOfUtc * 3600));
    };

    QTest::newRow("same day")
        << utc(2026, 11, 25, 10, 15) << utc(2026, 11, 25, 11, 40)
        << u"2026-11-25   10:15 – 11:40 UTC"_s;
    QTest::newRow("numbers are padded")
        << utc(2026, 1, 5, 3, 4) << utc(2026, 1, 5, 5, 6)
        << u"2026-01-05   03:04 – 05:06 UTC"_s;
    QTest::newRow("seconds are cut off, not rounded")
        << utc(2026, 11, 25, 10, 15, 59, 999) << utc(2026, 11, 25, 11, 40, 59, 999)
        << u"2026-11-25   10:15 – 11:40 UTC"_s;

    // Missing times
    QTest::newRow("no landing time")
        << utc(2026, 11, 25, 10, 15) << QDateTime()
        << u"2026-11-25   10:15 – --:-- UTC"_s;
    QTest::newRow("no takeoff time")
        << QDateTime() << utc(2026, 11, 25, 11, 40)
        << QString();
    QTest::newRow("no times")
        << QDateTime() << QDateTime()
        << QString();

    // The landing is on another day than the takeoff
    QTest::newRow("next day")
        << utc(2026, 11, 25, 23, 30) << utc(2026, 11, 26, 0, 30)
        << u"2026-11-25   23:30 – 00:30⁺¹ UTC"_s;
    QTest::newRow("next day, a minute after takeoff")
        << utc(2026, 11, 25, 23, 59) << utc(2026, 11, 26, 0, 0)
        << u"2026-11-25   23:59 – 00:00⁺¹ UTC"_s;
    QTest::newRow("next day, almost two days later")
        << utc(2026, 11, 25, 0, 0) << utc(2026, 11, 26, 23, 59)
        << u"2026-11-25   00:00 – 23:59⁺¹ UTC"_s;
    QTest::newRow("previous day")
        << utc(2026, 11, 25, 0, 10) << utc(2026, 11, 24, 23, 50)
        << u"2026-11-25   00:10 – 23:50⁻¹ UTC"_s;
    QTest::newRow("same day, landing before takeoff")
        << utc(2026, 11, 25, 11, 40) << utc(2026, 11, 25, 10, 15)
        << u"2026-11-25   11:40 – 10:15 UTC"_s;
    QTest::newRow("next year")
        << utc(2026, 12, 31, 23, 30) << utc(2027, 1, 1, 0, 30)
        << u"2026-12-31   23:30 – 00:30⁺¹ UTC"_s;
    QTest::newRow("leap day in between")
        << utc(2028, 2, 28, 23, 30) << utc(2028, 3, 1, 0, 30)
        << u"2028-02-28   23:30 – 00:30⁺² UTC"_s;
    QTest::newRow("twelve days later")
        << utc(2026, 11, 25, 10, 15) << utc(2026, 12, 7, 11, 40)
        << u"2026-11-25   10:15 – 11:40⁺¹² UTC"_s;
    QTest::newRow("twelve days earlier")
        << utc(2026, 12, 7, 10, 15) << utc(2026, 11, 25, 11, 40)
        << u"2026-12-07   10:15 – 11:40⁻¹² UTC"_s;

    // Every digit has its superscript
    const auto takeoff = utc(2026, 11, 25, 10, 15);
    QTest::newRow("digits 0 to 4")
        << takeoff << takeoff.addDays(10234)
        << u"2026-11-25   10:15 – 10:15⁺¹⁰²³⁴ UTC"_s;
    QTest::newRow("digits 5 to 9")
        << takeoff << takeoff.addDays(56789)
        << u"2026-11-25   10:15 – 10:15⁺⁵⁶⁷⁸⁹ UTC"_s;

    // Date, times and day count are those of UTC, whatever the time zone in
    // which the times are given
    QTest::newRow("zone ahead of UTC: one day there, two days in UTC")
        << zone(2, 2026, 11, 25, 0, 30) << zone(2, 2026, 11, 25, 2, 30)
        << u"2026-11-24   22:30 – 00:30⁺¹ UTC"_s;
    QTest::newRow("zone behind UTC: two days there, one day in UTC")
        << zone(-3, 2026, 11, 24, 23, 30) << zone(-3, 2026, 11, 25, 0, 30)
        << u"2026-11-25   02:30 – 03:30 UTC"_s;
    QTest::newRow("takeoff and landing in different zones")
        << zone(-8, 2026, 11, 25, 15, 0) << zone(1, 2026, 11, 26, 1, 30)
        << u"2026-11-25   23:00 – 00:30⁺¹ UTC"_s;
}


void tst_Flight::timeSummary()
{
    QFETCH(QDateTime, takeoff);
    QFETCH(QDateTime, landing);
    QFETCH(QString, expected);

    Flight flight;
    flight.setStartTime(takeoff);
    flight.setLandingTime(landing);

    QCOMPARE(flight.timeSummary(), expected);
}


QTEST_GUILESS_MAIN(tst_Flight)
#include "tst_Flight.moc"
