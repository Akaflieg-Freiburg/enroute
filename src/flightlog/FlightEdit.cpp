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

#include <QRegularExpression>
#include <QTimeZone>

#include <optional>

#include "flightlog/FlightEdit.h"

using namespace Qt::Literals::StringLiterals;


namespace {

// Parse a date entered by the user. Returns an invalid QDate unless the text
// is a valid calendar date in yyyy-MM-dd format.
auto parseDate(const QString& text) -> QDate
{
    static const QRegularExpression pattern(u"^(\\d{4})-(\\d{2})-(\\d{2})$"_s);
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return {};
    }
    return {match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt()};
}


// Parse a time entered by the user. Returns an invalid QTime unless the text
// is a valid time of day in HH:mm, H:mm, HHmm or Hmm format.
auto parseTime(const QString& text) -> QTime
{
    static const QRegularExpression pattern(u"^(\\d{1,2}):?(\\d{2})$"_s);
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return {};
    }
    return {match.captured(1).toInt(), match.captured(2).toInt()};
}


// Date and time of day, in UTC. Returns an invalid QDateTime unless both
// texts are valid.
auto parseDateTime(const QString& date, const QString& time) -> QDateTime
{
    const auto parsedDate = parseDate(date);
    const auto parsedTime = parseTime(time);
    if (!parsedDate.isValid() || !parsedTime.isValid()) {
        return {};
    }
    return {parsedDate, parsedTime, QTimeZone::UTC};
}


// Time of day in UTC as it is shown in a field, or an empty string if the
// time is invalid
auto timeText(const QDateTime& time) -> QString
{
    return time.isValid() ? time.toUTC().toString(u"HH:mm"_s) : QString();
}


// The fields show and deliver times with a resolution of one minute. If the
// edited time is the original time cut to the full minute, then the user did
// not change it, and the original time is kept, seconds included.
auto keepSeconds(const QDateTime& original, const QDateTime& edited) -> QDateTime
{
    if (!original.isValid() || !edited.isValid()) {
        return edited;
    }
    auto fullMinute = original.toUTC();
    fullMinute.setTime(QTime(fullMinute.time().hour(), fullMinute.time().minute()));
    return (fullMinute == edited) ? original : edited;
}


// Number of landings in a field: a number from 1 to 99, or nothing
auto parseLandings(const QString& text) -> std::optional<int>
{
    static const QRegularExpression pattern(u"^\\d+$"_s);
    if (!pattern.match(text).hasMatch()) {
        return {};
    }
    bool ok = false;
    const auto count = text.toInt(&ok);
    if (!ok || (count < 1) || (count > 99)) {
        return {};
    }
    return count;
}

} // namespace


Flightlog::FlightEdit::FlightEdit(const Flight& flight, const QDateTime& now)
    : m_original(flight)
    , m_dateIsAutomatic(!flight.startTime().isValid())
{
    const auto day = m_dateIsAutomatic ? now.toUTC().date() : flight.startTime().toUTC().date();

    m_texts[Departure] = flight.departureICAO();
    m_texts[Arrival] = flight.arrivalICAO();
    m_texts[Date] = day.toString(u"yyyy-MM-dd"_s);
    m_texts[OffBlock] = timeText(flight.offBlockTime());
    m_texts[Takeoff] = timeText(flight.startTime());
    m_texts[Landing] = timeText(flight.landingTime());
    m_texts[OnBlock] = timeText(flight.onBlockTime());
    m_texts[Pilot] = flight.pilotName();
    m_texts[Callsign] = flight.aircraftCallsign();
    m_texts[Comments] = flight.comments();
    // A flight has at least one landing
    m_texts[Landings] = QString::number(qMax(1, flight.landingCount()));
}


auto Flightlog::FlightEdit::newFlight(const QString& departure, const QString& arrival, const QString& callsign) -> Flight
{
    Flight flight;
    flight.setDepartureICAO(departure);
    flight.setArrivalICAO(arrival);
    flight.setAircraftCallsign(callsign);
    flight.setLandingCount(1);
    return flight;
}


void Flightlog::FlightEdit::setText(Field field, const QString& text, const QDateTime& now)
{
    m_texts[field] = text;

    if ((field != Takeoff) || !m_dateIsAutomatic) {
        return;
    }
    const auto time = parseTime(text);
    if (!time.isValid()) {
        return;
    }
    // The most recent time that matches the takeoff field
    const auto today = now.toUTC().date();
    const QDateTime takeoff(today, time, QTimeZone::UTC);
    m_texts[Date] = ((takeoff > now) ? today.addDays(-1) : today).toString(u"yyyy-MM-dd"_s);
}


void Flightlog::FlightEdit::pickDate(const QString& date)
{
    m_texts[Date] = date;
    m_dateIsAutomatic = false;
}


auto Flightlog::FlightEdit::result(const QDateTime& now) const -> Result
{
    Result result;

    auto edited = flightFromTexts(m_texts[Departure], m_texts[Arrival], m_texts[Date], m_texts[OffBlock], m_texts[Takeoff],
                                  m_texts[Landing], m_texts[OnBlock], m_texts[Pilot], m_texts[Callsign], m_texts[Comments]);
    // A flight has at least one landing. An empty field means one. So does a
    // field that is not acceptable; the flight cannot be saved then.
    const auto landings = parseLandings(m_texts[Landings]);
    edited.setLandingCount(landings.value_or(1));
    result.flight = applyEdits(m_original, edited);

    const auto takeoff = result.flight.startTime();
    auto describe = [&now, &takeoff](const QString& text, const QDateTime& time) {
        FlightEditTime description;
        description.m_time = time;
        description.m_acceptable = text.trimmed().isEmpty() || parseTime(text).isValid();
        description.m_inFuture = time.isValid() && (time > now);
        if (time.isValid() && takeoff.isValid()) {
            description.m_dayOffset = static_cast<int>(takeoff.toUTC().date().daysTo(time.toUTC().date()));
        }
        return description;
    };
    result.offBlock = describe(m_texts[OffBlock], result.flight.offBlockTime());
    result.takeoff = describe(m_texts[Takeoff], takeoff);
    result.landing = describe(m_texts[Landing], result.flight.landingTime());
    result.onBlock = describe(m_texts[OnBlock], result.flight.onBlockTime());
    result.dateValid = isValidDate(m_texts[Date]);
    result.landingsAcceptable = m_texts[Landings].isEmpty() || landings.has_value();

    //
    // Errors. Date and takeoff time are mandatory. The other times may be
    // left empty but must be valid otherwise: a time that cannot be
    // interpreted would be dropped from the saved flight.
    //
    if (!result.dateValid) {
        result.errors << Error::InvalidDate;
    }
    if (!result.offBlock.acceptable()) {
        result.errors << Error::InvalidOffBlockTime;
    }
    if (m_texts[Takeoff].trimmed().isEmpty()) {
        result.errors << Error::NoTakeoffTime;
    } else if (!result.takeoff.acceptable()) {
        result.errors << Error::InvalidTakeoffTime;
    }
    if (!result.landing.acceptable()) {
        result.errors << Error::InvalidLandingTime;
    }
    if (!result.onBlock.acceptable()) {
        result.errors << Error::InvalidOnBlockTime;
    }
    // The times are in order: if one is in the future, all later ones are as
    // well. Name the first one only.
    if (result.offBlock.inFuture()) {
        result.errors << Error::OffBlockTimeInFuture;
    } else if (result.takeoff.inFuture()) {
        result.errors << Error::TakeoffTimeInFuture;
    } else if (result.landing.inFuture()) {
        result.errors << Error::LandingTimeInFuture;
    } else if (result.onBlock.inFuture()) {
        result.errors << Error::OnBlockTimeInFuture;
    }
    if (!result.landingsAcceptable) {
        result.errors << Error::InvalidLandingCount;
    }

    //
    // Warnings
    //
    const auto offBlock = result.flight.offBlockTime();
    const auto landing = result.flight.landingTime();
    const auto onBlock = result.flight.onBlockTime();
    const qint64 hour = 60 * 60;
    if (m_texts[Departure].trimmed().isEmpty()) {
        result.warnings << Warning::NoDeparture;
    }
    // A flight without landing time may still be in progress
    if (m_texts[Arrival].trimmed().isEmpty() && landing.isValid()) {
        result.warnings << Warning::NoArrival;
    }
    if (offBlock.isValid() && takeoff.isValid() && (offBlock.msecsTo(takeoff) > hour * 1000)) {
        result.warnings << Warning::LongTaxiOut;
    }
    if (takeoff.isValid() && landing.isValid() && (takeoff.msecsTo(landing) > 12 * hour * 1000)) {
        result.warnings << Warning::LongFlight;
    }
    if (landing.isValid() && onBlock.isValid() && (landing.msecsTo(onBlock) > hour * 1000)) {
        result.warnings << Warning::LongTaxiIn;
    }

    return result;
}


auto Flightlog::FlightEdit::isValidDate(const QString& date) -> bool
{
    return parseDate(date).isValid();
}


auto Flightlog::FlightEdit::isValidTime(const QString& time) -> bool
{
    return parseTime(time).isValid();
}


auto Flightlog::FlightEdit::normalizedTime(const QString& time) -> QString
{
    const auto parsed = parseTime(time);
    if (!parsed.isValid()) {
        return time;
    }
    return parsed.toString(u"HH:mm"_s);
}


auto Flightlog::FlightEdit::flightFromTexts(const QString& departure, const QString& arrival, const QString& date, const QString& offBlock,
                                            const QString& takeoff, const QString& landing, const QString& onBlock, const QString& pilot,
                                            const QString& callsign, const QString& comments) -> Flight
{
    Flight f;
    f.setDepartureICAO(departure);
    f.setArrivalICAO(arrival);

    // The date is the date of the takeoff. Place the other times around the
    // takeoff, so that a flight can pass midnight UTC.
    const auto startTime = parseDateTime(date, takeoff);
    auto offBlockTime = parseDateTime(date, offBlock);
    auto landingTime = parseDateTime(date, landing);
    auto onBlockTime = parseDateTime(date, onBlock);
    if (startTime.isValid()) {
        if (offBlockTime.isValid() && (offBlockTime > startTime)) {
            offBlockTime = offBlockTime.addDays(-1);
        }
        if (landingTime.isValid() && (landingTime < startTime)) {
            landingTime = landingTime.addDays(1);
        }
        // The landing time is less than a day after the takeoff, so that
        // this loop runs twice at most.
        const auto& arrivalTime = landingTime.isValid() ? landingTime : startTime;
        while (onBlockTime.isValid() && (onBlockTime < arrivalTime)) {
            onBlockTime = onBlockTime.addDays(1);
        }
    }
    f.setOffBlockTime(offBlockTime);
    f.setStartTime(startTime);
    f.setLandingTime(landingTime);
    f.setOnBlockTime(onBlockTime);
    f.setPilotName(pilot);
    f.setAircraftCallsign(callsign);
    f.setComments(comments);
    f.setLandingCount(1);
    return f;
}


auto Flightlog::FlightEdit::applyEdits(const Flight& original, const Flight& edited) -> Flight
{
    // Start from the original, so that the fields that cannot be edited
    // (identity, track file, coordinates) are kept by default.
    auto f = original;

    // Discard a coordinate only when the code of its airfield actually
    // changes. If the code is unchanged, the coordinate is left exactly as
    // it was. This is what protects a coordinate from a real GPS fix (from
    // automatic detection or the "End Flight" button) from being replaced
    // by the charted position of the airfield just because some other field
    // was edited.
    if (edited.departureICAO() != original.departureICAO()) {
        f.setDepartureCoordinate({});
    }
    if (edited.arrivalICAO() != original.arrivalICAO()) {
        f.setArrivalCoordinate({});
    }

    f.setDepartureICAO(edited.departureICAO());
    f.setArrivalICAO(edited.arrivalICAO());
    f.setOffBlockTime(keepSeconds(original.offBlockTime(), edited.offBlockTime()));
    f.setStartTime(keepSeconds(original.startTime(), edited.startTime()));
    f.setLandingTime(keepSeconds(original.landingTime(), edited.landingTime()));
    f.setOnBlockTime(keepSeconds(original.onBlockTime(), edited.onBlockTime()));
    f.setPilotName(edited.pilotName());
    f.setAircraftCallsign(edited.aircraftCallsign());
    f.setComments(edited.comments());
    f.setLandingCount(edited.landingCount());
    return f;
}
