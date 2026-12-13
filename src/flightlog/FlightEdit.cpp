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


// The time cut to the full minute, in UTC. This is the time as a field shows
// it.
auto fullMinute(const QDateTime& time) -> QDateTime
{
    if (!time.isValid()) {
        return {};
    }
    auto result = time.toUTC();
    result.setTime(QTime(result.time().hour(), result.time().minute()));
    return result;
}


// The fields show and deliver times with a resolution of one minute. If the
// edited time is the original time cut to the full minute, then the user did
// not change it, and the original time is kept, seconds included.
auto keepSeconds(const QDateTime& original, const QDateTime& edited) -> QDateTime
{
    if (!original.isValid() || !edited.isValid()) {
        return edited;
    }
    return (fullMinute(original) == edited) ? original : edited;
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

    m_initialTexts = m_texts;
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
    store(field, text);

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
    store(Date, ((takeoff > now) ? today.addDays(-1) : today).toString(u"yyyy-MM-dd"_s));
}


void Flightlog::FlightEdit::pickDate(const QString& date)
{
    store(Date, date);
    m_dateIsAutomatic = false;
}


void Flightlog::FlightEdit::store(Field field, const QString& text)
{
    m_texts[field] = text;
    if (text != m_initialTexts[field]) {
        m_touched[field] = true;
    }
}


auto Flightlog::FlightEdit::result(const QDateTime& now) const -> Result
{
    Result result;

    // Start from the original, so that what cannot be edited (identity,
    // track file, coordinates) is kept by default.
    auto& flight = result.flight;
    flight = m_original;

    flight.setDepartureICAO(m_texts[Departure]);
    flight.setArrivalICAO(m_texts[Arrival]);
    // Discard a coordinate only when the code of its airfield actually
    // changes. If the code is unchanged, the coordinate is left exactly as
    // it was. This is what protects a coordinate from a real GPS fix (from
    // automatic detection or the "End Flight" button) from being replaced
    // by the charted position of the airfield just because some other field
    // was edited.
    if (flight.departureICAO() != m_original.departureICAO()) {
        flight.setDepartureCoordinate({});
    }
    if (flight.arrivalICAO() != m_original.arrivalICAO()) {
        flight.setArrivalCoordinate({});
    }

    const auto times = placedTimes();
    flight.setOffBlockTime(times.offBlock);
    flight.setStartTime(times.takeoff);
    flight.setLandingTime(times.landing);
    flight.setOnBlockTime(times.onBlock);

    flight.setPilotName(m_texts[Pilot]);
    flight.setAircraftCallsign(m_texts[Callsign]);
    flight.setComments(m_texts[Comments]);
    // A flight has at least one landing. An empty field means one. So does a
    // field that is not acceptable; the flight cannot be saved then.
    const auto landings = parseLandings(m_texts[Landings]);
    flight.setLandingCount(landings.value_or(1));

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
    // Times in the wrong order are compared at the full minute, as the
    // fields show them. Times that this class places are never in the wrong
    // order; times that it keeps can be.
    if (offBlock.isValid() && takeoff.isValid()) {
        if (fullMinute(offBlock) > fullMinute(takeoff)) {
            result.warnings << Warning::OffBlockAfterTakeoff;
        } else if (offBlock.msecsTo(takeoff) > hour * 1000) {
            result.warnings << Warning::LongTaxiOut;
        }
    }
    if (takeoff.isValid() && landing.isValid()) {
        if (fullMinute(landing) < fullMinute(takeoff)) {
            result.warnings << Warning::LandingBeforeTakeoff;
        } else if (takeoff.msecsTo(landing) > 12 * hour * 1000) {
            result.warnings << Warning::LongFlight;
        }
    }
    if (landing.isValid() && onBlock.isValid()) {
        if (fullMinute(onBlock) < fullMinute(landing)) {
            result.warnings << Warning::OnBlockBeforeLanding;
        } else if (landing.msecsTo(onBlock) > hour * 1000) {
            result.warnings << Warning::LongTaxiIn;
        }
    } else if (takeoff.isValid() && onBlock.isValid() && (fullMinute(onBlock) < fullMinute(takeoff))) {
        result.warnings << Warning::OnBlockBeforeTakeoff;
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


auto Flightlog::FlightEdit::placedTimes() const -> Times
{
    Times times;
    const auto& date = m_texts[Date];

    // A time stays as it is while the user touches neither its field nor a
    // field that decides about its day.
    const bool takeoffTouched = m_touched[Date] || m_touched[Takeoff];
    const bool landingTouched = takeoffTouched || m_touched[Landing];

    // The times are placed at the full minute, as the fields show them. The
    // takeoff and the landing at the full minute are what the other times
    // are compared with.
    const auto takeoff = parseDateTime(date, m_texts[Takeoff]);
    times.takeoff = keepSeconds(m_original.startTime(), takeoff);

    if (!takeoffTouched && !m_touched[OffBlock]) {
        times.offBlock = m_original.offBlockTime();
    } else {
        auto offBlock = parseDateTime(date, m_texts[OffBlock]);
        if (takeoff.isValid() && offBlock.isValid() && (offBlock > takeoff)) {
            offBlock = offBlock.addDays(-1);
        }
        times.offBlock = keepSeconds(m_original.offBlockTime(), offBlock);
    }

    QDateTime landing;
    if (!landingTouched) {
        times.landing = m_original.landingTime();
        landing = fullMinute(times.landing);
    } else {
        landing = parseDateTime(date, m_texts[Landing]);
        if (takeoff.isValid() && landing.isValid() && (landing < takeoff)) {
            landing = landing.addDays(1);
        }
        times.landing = keepSeconds(m_original.landingTime(), landing);
    }

    if (!landingTouched && !m_touched[OnBlock]) {
        times.onBlock = m_original.onBlockTime();
    } else {
        auto onBlock = parseDateTime(date, m_texts[OnBlock]);
        const auto& arrival = landing.isValid() ? landing : takeoff;
        if (takeoff.isValid() && onBlock.isValid() && (onBlock < arrival)) {
            // The day of the arrival, or the day after it
            onBlock = onBlock.addDays(onBlock.date().daysTo(arrival.date()));
            if (onBlock < arrival) {
                onBlock = onBlock.addDays(1);
            }
        }
        times.onBlock = keepSeconds(m_original.onBlockTime(), onBlock);
    }

    return times;
}
