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

#include <QDateTime>
#include <QTimeZone>

#include "flightlog/FlightLogExportForeFlight.h"

using namespace Qt::Literals::StringLiterals;


auto Flightlog::FlightLogExportForeFlight::toCSV(const QList<Flight>& flights) -> QByteArray
{
    if (flights.isEmpty()) {
        return {};
    }

    // Wrap a CSV field in double-quotes if it contains commas, quotes, or line breaks
    auto csvField = [](const QString& s) -> QString {
        if (s.contains(u',') || s.contains(u'"') || s.contains(u'\n') || s.contains(u'\r')) {
            return u'"' + QString(s).replace(u'"', u"\"\""_s) + u'"';
        }
        return s;
    };

    // Format a QDateTime as HH:MM UTC; empty string if invalid
    auto timeHHMM = [](const QDateTime& dt) -> QString {
        return dt.isValid() ? dt.toUTC().toString(u"HH:mm"_s) : QString();
    };

    // A QDateTime without its seconds, which is what timeHHMM() writes
    auto toTheMinute = [](const QDateTime& dt) -> QDateTime {
        const auto utc = dt.toUTC();
        return {utc.date(), QTime(utc.time().hour(), utc.time().minute()), QTimeZone::UTC};
    };

    // The time from one of two times to the other, in decimal hours with two
    // decimals. ForeFlight asks for decimal hours in this column. One decimal
    // is not enough: a flight of two minutes would be written as 0.0. A
    // hundredth of an hour is 36 seconds, so that every number of minutes has
    // a value of its own, and a reader that rounds to the minute gets the
    // minutes back.
    //
    // The time is the one between the two as this file gives them, to the
    // minute and without the seconds, so that the columns agree. Empty if one
    // of the two times is missing, or if the second is not after the first.
    auto hoursBetween = [&toTheMinute](const QDateTime& from, const QDateTime& to) -> QString {
        if (!from.isValid() || !to.isValid() || from >= to) {
            return {};
        }
        const auto minutes = toTheMinute(from).secsTo(toTheMinute(to)) / 60;
        const auto hundredths = (minutes * 100 + 30) / 60;
        return u"%1.%2"_s.arg(hundredths / 100).arg(hundredths % 100, 2, 10, QChar(u'0'));
    };

    // The ID of the aircraft in both tables: the callsign without surrounding
    // spaces, in upper case. The flight log keeps callsigns as the user typed
    // them. ForeFlight matches the IDs of the flights to those of the aircraft
    // table; whether case counts there is not documented, so that one
    // spelling is written for both.
    auto aircraftID = [](const Flight& flight) -> QString {
        return flight.aircraftCallsign().trimmed().toUpper();
    };

    // Person1: the pilot, in the packed format "name;role;email;phone" of
    // ForeFlight, as in the sample file of the template ("Bob Smith;PIC;").
    // The name field of the flight log is the pilot in command, as in the
    // IGC header. A semicolon would split the name, so it becomes a comma.
    auto pilot = [](const Flight& flight) -> QString {
        const auto name = flight.pilotName().trimmed();
        if (name.isEmpty()) {
            return {};
        }
        return QString(name).replace(u';', u',') + u";PIC;"_s;
    };

    // Produce the exact two-table structure of the official ForeFlight
    // Logbook Import template: magic row, blank, Aircraft Table, blank, Flights Table.
    QString csv;

    // Row 1: magic identifier; row 2: blank
    csv += u"ForeFlight Logbook Import\r\n"_s;
    csv += u"\r\n"_s;

    // ── Aircraft Table ────────────────────────────────────────────────────
    csv += u"Aircraft Table\r\n"_s;
    csv += u"Text,Text,Text,YYYY,Text,Text,Text,Text,Text,Boolean,Boolean,Boolean,Boolean\r\n"_s;
    csv += u"AircraftID,EquipmentType,TypeCode,Year,Make,Model,GearType,EngineType,Category/Class,Complex,High Performance,Pressurized,TAA\r\n"_s;

    {
        QStringList seenAircraft;
        for (const auto& f : std::as_const(flights))
        {
            const QString id = aircraftID(f);
            if (!id.isEmpty() && !seenAircraft.contains(id))
            {
                seenAircraft.append(id);
                csv += csvField(id) + u",aircraft,,,,,,,,,,,\r\n"_s;
            }
        }
    }

    csv += u"\r\n"_s;

    // ── Flights Table ─────────────────────────────────────────────────────
    csv += u"Flights Table\r\n"_s;

    // Type row (matches ForeFlight template column order exactly)
    csv += u"Date,Text,Text,Text,Text,"
           u"HH:MM,HH:MM,HH:MM,HH:MM,HH:MM,HH:MM,"
           u"Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
           u"Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
           u"Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
           u"Decimal or HH:MM,Decimal or HH:MM,Number,Decimal,"
           u"Number,Number,Number,Number,Number,"
           u"Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,"
           u"Decimal,Decimal,Decimal,Decimal,Number,"
           u"Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,"
           u"Decimal or HH:MM,Decimal or HH:MM,Decimal or HH:MM,Text,Text,"
           u"Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,Packed Detail,"
           u"Text,Boolean,Boolean,Boolean,Boolean,Boolean\r\n"_s;

    // Column names row
    csv += u"Date,AircraftID,From,To,Route,"
           u"TimeOut,TimeOff,TimeOn,TimeIn,OnDuty,OffDuty,"
           u"TotalTime,PIC,SIC,Night,Solo,CrossCountry,PICUS,MultiPilot,IFR,"
           u"Examiner,NVG,NVGOps,Distance,"
           u"DayTakeoffs,DayLandingsFullStop,NightTakeoffs,NightLandingsFullStop,AllLandings,"
           u"ActualInstrument,SimulatedInstrument,GroundTraining,GroundTrainingGiven,"
           u"HobbsStart,HobbsEnd,TachStart,TachEnd,Holds,"
           u"Approach1,Approach2,Approach3,Approach4,Approach5,Approach6,"
           u"DualGiven,DualReceived,SimulatedFlight,InstructorName,InstructorComments,"
           u"Person1,Person2,Person3,Person4,Person5,Person6,"
           u"PilotComments,Flight Review,IPC,Checkride,FAA 61.58,NVG Proficiency\r\n"_s;

    for (const auto& flight : std::as_const(flights)) {
        const QString date = flight.startTime().isValid()
            ? flight.startTime().toUTC().date().toString(u"yyyy-MM-dd"_s)
            : QString();

        // TotalTime: the block time, from TimeOut to TimeIn, if the flight
        // has both. This is the flight time of an aeroplane or a TMG in
        // EASA FCL.010, and the total time that ForeFlight itself assumes.
        // Block times come only from the user. Without them, as for a
        // sailplane or a flight from the automatic detection, the total time
        // is the time from TimeOff to TimeOn, the flight time of a sailplane
        // in FCL.010.
        auto totalTime = hoursBetween(flight.offBlockTime(), flight.onBlockTime());
        if (totalTime.isEmpty()) {
            totalTime = hoursBetween(flight.startTime(), flight.landingTime());
        }

        // AllLandings covers all landing types; we don't split day/night/touch-and-go
        const QString allLandings = flight.landingCount() > 0
            ? QString::number(flight.landingCount()) : QString();

        csv += csvField(date)                              + u","_s; // Date
        csv += csvField(aircraftID(flight))                + u","_s; // AircraftID
        csv += csvField(flight.departureICAO())            + u","_s; // From
        csv += csvField(flight.arrivalICAO())              + u","_s; // To
        csv +=                                               u","_s; // Route
        csv += csvField(timeHHMM(flight.offBlockTime()))   + u","_s; // TimeOut
        csv += csvField(timeHHMM(flight.startTime()))      + u","_s; // TimeOff
        csv += csvField(timeHHMM(flight.landingTime()))    + u","_s; // TimeOn
        csv += csvField(timeHHMM(flight.onBlockTime()))    + u","_s; // TimeIn
        csv +=                                               u","_s; // OnDuty
        csv +=                                               u","_s; // OffDuty
        csv += csvField(totalTime)                         + u","_s; // TotalTime
        csv +=                                               u","_s; // PIC
        csv +=                                               u","_s; // SIC
        csv +=                                               u","_s; // Night
        csv +=                                               u","_s; // Solo
        csv +=                                               u","_s; // CrossCountry
        csv +=                                               u","_s; // PICUS
        csv +=                                               u","_s; // MultiPilot
        csv +=                                               u","_s; // IFR
        csv +=                                               u","_s; // Examiner
        csv +=                                               u","_s; // NVG
        csv +=                                               u","_s; // NVGOps
        csv +=                                               u","_s; // Distance
        csv +=                                               u","_s; // DayTakeoffs
        csv +=                                               u","_s; // DayLandingsFullStop
        csv +=                                               u","_s; // NightTakeoffs
        csv +=                                               u","_s; // NightLandingsFullStop
        csv += csvField(allLandings)                       + u","_s; // AllLandings
        csv +=                                               u","_s; // ActualInstrument
        csv +=                                               u","_s; // SimulatedInstrument
        csv +=                                               u","_s; // GroundTraining
        csv +=                                               u","_s; // GroundTrainingGiven
        csv +=                                               u","_s; // HobbsStart
        csv +=                                               u","_s; // HobbsEnd
        csv +=                                               u","_s; // TachStart
        csv +=                                               u","_s; // TachEnd
        csv +=                                               u","_s; // Holds
        csv +=                                               u","_s; // Approach1
        csv +=                                               u","_s; // Approach2
        csv +=                                               u","_s; // Approach3
        csv +=                                               u","_s; // Approach4
        csv +=                                               u","_s; // Approach5
        csv +=                                               u","_s; // Approach6
        csv +=                                               u","_s; // DualGiven
        csv +=                                               u","_s; // DualReceived
        csv +=                                               u","_s; // SimulatedFlight
        csv +=                                               u","_s; // InstructorName
        csv +=                                               u","_s; // InstructorComments
        csv += csvField(pilot(flight))                     + u","_s; // Person1
        csv +=                                               u","_s; // Person2
        csv +=                                               u","_s; // Person3
        csv +=                                               u","_s; // Person4
        csv +=                                               u","_s; // Person5
        csv +=                                               u","_s; // Person6
        csv += csvField(flight.comments())                 + u","_s; // PilotComments
        csv +=                                               u","_s; // Flight Review
        csv +=                                               u","_s; // IPC
        csv +=                                               u","_s; // Checkride
        csv +=                                               u","_s; // FAA 61.58
        csv +=                                             u"\r\n"_s; // NVG Proficiency (last)
    }

    return csv.toUtf8();
}
