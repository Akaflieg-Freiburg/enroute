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

#pragma once

#include <QDateTime>
#include <QList>
#include <QQmlEngine>
#include <QString>

#include <array>

#include "flightlog/Flight.h"

namespace Flightlog {

/*! \brief One of the four times of a flight, as the flight editor shows it
 *
 *  The flight editor has a text field for each of the times off-block,
 *  takeoff, landing and on-block. This class describes what the content of
 *  such a field means.
 */
class FlightEditTime
{
    Q_GADGET
    QML_VALUE_TYPE(flightEditTime)

    /*! \brief The time as it will be saved
     *
     *  Invalid if the field is empty or cannot be interpreted.
     */
    Q_PROPERTY(QDateTime time READ time)

    /*! \brief True if the field is empty or holds a valid time of day */
    Q_PROPERTY(bool acceptable READ acceptable)

    /*! \brief True if the time lies in the future */
    Q_PROPERTY(bool inFuture READ inFuture)

    /*! \brief Difference in UTC calendar days from the takeoff to the time
     *
     *  Zero if the time or the takeoff time is invalid.
     */
    Q_PROPERTY(int dayOffset READ dayOffset)

public:
    /*! \brief Getter function for property of the same name
     *
     *  @returns Property time
     */
    [[nodiscard]] auto time() const -> QDateTime { return m_time; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property acceptable
     */
    [[nodiscard]] auto acceptable() const -> bool { return m_acceptable; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property inFuture
     */
    [[nodiscard]] auto inFuture() const -> bool { return m_inFuture; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property dayOffset
     */
    [[nodiscard]] auto dayOffset() const -> int { return m_dayOffset; }

    /*! \brief Comparison operator
     *
     *  @param other Object to compare with
     *  @returns True if all properties are equal
     */
    [[nodiscard]] auto operator==(const FlightEditTime& other) const -> bool = default;

private:
    friend class FlightEdit;

    QDateTime m_time;
    bool m_acceptable {true};
    bool m_inFuture {false};
    int m_dayOffset {0};
};


/*! \brief The content of the flight editor, and what it means
 *
 *  The flight editor shows a flight of the flight log in text fields and
 *  lets the user change it. This class holds the texts of the fields. It
 *  computes the flight that the texts stand for, and it finds the problems
 *  that keep the flight from being saved or that the user should look at.
 *
 *  All dates and times are UTC. The editor has one date, the date of the
 *  takeoff, and a time of day for each of off-block, takeoff, landing and
 *  on-block. The times are placed around the takeoff, so that a flight can
 *  pass midnight UTC: an off-block time later in the day than the takeoff
 *  belongs to the previous day, a landing time earlier in the day than the
 *  takeoff belongs to the next day, and the on-block time is the first such
 *  time that is not before the landing (or the takeoff, if there is no
 *  landing time). Without a valid takeoff time, all times are on the given
 *  date.
 *
 *  What the user does not change stays as it is.
 *
 *  - A time stays as it is while the user touches neither its field nor a
 *    field that decides about its day: the date and the takeoff time for all
 *    times, and the landing time for the on-block time. This also holds for
 *    a time on a day where the rules above would not place it, for instance
 *    a landing three days after the takeoff. Such a flight can come from an
 *    import. The editor shows it as it is, and editing the name of the pilot
 *    does not move its landing.
 *
 *  - A field is touched once its text has differed from the text that the
 *    constructor gave it, also if that text is restored later. The time of
 *    a touched field is placed by the rules above. Clearing a field and
 *    typing its time again is therefore how the user moves a time to the
 *    day where the rules place it.
 *
 *  - The fields show times with a resolution of one minute. A time that is
 *    placed where the time of the original flight is, cut to the full
 *    minute, counts as unchanged: the original time is kept, seconds
 *    included.
 *
 *  - A coordinate is kept as long as the code of its airfield is unchanged.
 *    Edits to other fields therefore never replace a coordinate that came
 *    from a real GPS fix with the charted position of the airfield. If the
 *    code changes, the coordinate is discarded. This class does not look up
 *    coordinates in the maps.
 *
 *  - The identity of the flight and its track file are never changed.
 *
 *  The class does not use other parts of the app, so that it can be tested
 *  on its own. The current time is an argument where it is needed. The class
 *  has no user-visible texts: it names problems by the enumerations Error and
 *  Warning. The QML type FlightEditor makes this class available to the
 *  dialog.
 */
class FlightEdit
{
public:
    /*! \brief The text fields of the editor */
    enum Field : quint8 {
        /*! \brief Departure airfield: ICAO code or, for an airfield without code, its name */
        Departure,

        /*! \brief Arrival airfield, as Departure */
        Arrival,

        /*! \brief Date of the takeoff, in yyyy-MM-dd format */
        Date,

        /*! \brief Off-block time, in a format that isValidTime() accepts, or empty */
        OffBlock,

        /*! \brief Takeoff time, as OffBlock. A flight cannot be saved without it. */
        Takeoff,

        /*! \brief Landing time, as OffBlock */
        Landing,

        /*! \brief On-block time, as OffBlock */
        OnBlock,

        /*! \brief Name of the pilot */
        Pilot,

        /*! \brief Callsign of the aircraft */
        Callsign,

        /*! \brief Comments */
        Comments,

        /*! \brief Number of landings, from 1 to 99. An empty field means one. */
        Landings
    };

    /*! \brief Problems that keep the flight from being saved */
    enum class Error : quint8 {
        /*! \brief The date is not a calendar date in yyyy-MM-dd format */
        InvalidDate,

        /*! \brief The off-block field is neither empty nor a time */
        InvalidOffBlockTime,

        /*! \brief The takeoff field is empty */
        NoTakeoffTime,

        /*! \brief The takeoff field is not a time */
        InvalidTakeoffTime,

        /*! \brief The landing field is neither empty nor a time */
        InvalidLandingTime,

        /*! \brief The on-block field is neither empty nor a time */
        InvalidOnBlockTime,

        /*! \brief The off-block time lies in the future, and all later times with it */
        OffBlockTimeInFuture,

        /*! \brief The takeoff time lies in the future, and all later times with it */
        TakeoffTimeInFuture,

        /*! \brief The landing time lies in the future, and the on-block time with it */
        LandingTimeInFuture,

        /*! \brief The on-block time lies in the future */
        OnBlockTimeInFuture,

        /*! \brief The field for the number of landings is neither empty nor a number from 1 to 99 */
        InvalidLandingCount
    };

    /*! \brief Entries that can be saved, but are probably incomplete or mistyped
     *
     *  Four of the warnings are about times in the wrong order. This class
     *  never places times in the wrong order. These warnings are for times
     *  that the flight had already and that the user did not touch.
     */
    enum class Warning : quint8 {
        /*! \brief The departure field is empty */
        NoDeparture,

        /*! \brief The flight has a landing time, but the arrival field is empty */
        NoArrival,

        /*! \brief The off-block time is after the takeoff */
        OffBlockAfterTakeoff,

        /*! \brief More than one hour between off-block and takeoff */
        LongTaxiOut,

        /*! \brief The landing is before the takeoff */
        LandingBeforeTakeoff,

        /*! \brief More than twelve hours between takeoff and landing
         *
         *  This is also what catches a landing time that is mistakenly earlier
         *  than the takeoff time: it is placed on the next day.
         */
        LongFlight,

        /*! \brief The on-block time is before the landing */
        OnBlockBeforeLanding,

        /*! \brief More than one hour between landing and on-block */
        LongTaxiIn,

        /*! \brief The flight has no landing time, and the on-block time is before the takeoff */
        OnBlockBeforeTakeoff
    };

    /*! \brief What the content of the editor means */
    struct Result
    {
        /*! \brief The flight as it will be saved */
        Flight flight;

        /*! \brief Problems that keep the flight from being saved, in the order of the fields
         *
         *  The times are in order, so that all times after a time in the
         *  future are in the future as well. Only the first of them is named.
         */
        QList<Error> errors;

        /*! \brief Problems that the user should look at, in the order of the fields */
        QList<Warning> warnings;

        /*! \brief True if the date field holds a calendar date */
        bool dateValid {false};

        /*! \brief True if the field for the number of landings is empty or holds a number from 1 to 99 */
        bool landingsAcceptable {false};

        /*! \brief The off-block time */
        FlightEditTime offBlock;

        /*! \brief The takeoff time */
        FlightEditTime takeoff;

        /*! \brief The landing time */
        FlightEditTime landing;

        /*! \brief The on-block time */
        FlightEditTime onBlock;
    };

    /*! \brief Constructs an editor whose fields are all empty */
    FlightEdit() = default;

    /*! \brief Constructs an editor for a flight
     *
     *  Sets the texts of the fields from the flight. A flight without valid
     *  takeoff time is a new flight: its date is the current day, and the
     *  date is automatic, see dateIsAutomatic().
     *
     *  @param flight The flight to edit
     *  @param now The current time
     */
    FlightEdit(const Flight& flight, const QDateTime& now);

    /*! \brief A new flight, for the user to complete
     *
     *  @param departure Departure airfield, or empty
     *  @param arrival Arrival airfield, or empty
     *  @param callsign Callsign of the aircraft, or empty
     *  @returns A flight with a new identity, one landing and no times
     */
    [[nodiscard]] static auto newFlight(const QString& departure, const QString& arrival, const QString& callsign) -> Flight;

    /*! \brief The flight that is edited
     *
     *  @returns The flight as it was given to the constructor
     */
    [[nodiscard]] auto original() const -> Flight { return m_original; }

    /*! \brief Text of a field
     *
     *  @param field The field
     *  @returns The text
     */
    [[nodiscard]] auto text(Field field) const -> QString { return m_texts.at(field); }

    /*! \brief Set the text of a field
     *
     *  This is for the text fields, which report every change of their
     *  content. While the date is automatic, a valid time in the field
     *  Takeoff also sets the field Date, see dateIsAutomatic(). To set the
     *  date that the user picked, use pickDate().
     *
     *  @param field The field
     *  @param text The text
     *  @param now The current time
     */
    void setText(Field field, const QString& text, const QDateTime& now);

    /*! \brief Whether the date follows the takeoff time
     *
     *  For a new flight, the date is set so that the takeoff is the most
     *  recent time that matches the takeoff field: the current day, or the
     *  day before if the takeoff would otherwise lie in the future. A flight
     *  that is logged within a day after its takeoff thus needs no date
     *  input, also when midnight UTC lies in between. This ends when the
     *  user picks a date.
     *
     *  @returns True if the date is automatic
     */
    [[nodiscard]] auto dateIsAutomatic() const -> bool { return m_dateIsAutomatic; }

    /*! \brief Set the date that the user picked
     *
     *  Sets the field Date. The date is no longer automatic.
     *
     *  @param date Date in yyyy-MM-dd format
     */
    void pickDate(const QString& date);

    /*! \brief What the content of the editor means
     *
     *  @param now The current time
     *  @returns The flight that the texts stand for, and its problems
     */
    [[nodiscard]] auto result(const QDateTime& now) const -> Result;

    /*! \brief Check a date string, as entered by the user
     *
     *  Leading and trailing whitespace is ignored.
     *
     *  @param date Date string
     *  @returns True if the string is a valid calendar date in yyyy-MM-dd
     *  format
     */
    [[nodiscard]] static auto isValidDate(const QString& date) -> bool;

    /*! \brief Check a time string, as entered by the user
     *
     *  Leading and trailing whitespace is ignored.
     *
     *  @param time Time string
     *  @returns True if the string is a valid time of day in HH:mm, H:mm,
     *  HHmm or Hmm format
     */
    [[nodiscard]] static auto isValidTime(const QString& time) -> bool;

    /*! \brief Bring a time string into the format HH:mm
     *
     *  Editors accept the time formats of isValidTime() while the user types,
     *  and show the time in one format once the input is finished.
     *
     *  @param time Time string
     *  @returns The time in HH:mm format if isValidTime() accepts @p time,
     *  and @p time unchanged otherwise
     */
    [[nodiscard]] static auto normalizedTime(const QString& time) -> QString;

private:
    static constexpr int fieldCount = 11;

    // The four times of the flight
    struct Times
    {
        QDateTime offBlock;
        QDateTime takeoff;
        QDateTime landing;
        QDateTime onBlock;
    };

    // The times that the fields stand for, by the rules that are described
    // for this class. A time whose field isValidTime() rejects, or any time
    // combined with a date that isValidDate() rejects, is invalid.
    [[nodiscard]] auto placedTimes() const -> Times;

    // Set the text of a field, and note whether the field is touched
    void store(Field field, const QString& text);

    // The flight that is edited
    Flight m_original;

    // Texts of the fields, indexed by Field
    std::array<QString, fieldCount> m_texts;

    // Texts of the fields as the constructor set them
    std::array<QString, fieldCount> m_initialTexts;

    // For each field, whether its text has differed from the initial text
    // at some time. A field that is touched stays touched, also if the
    // initial text is restored.
    std::array<bool, fieldCount> m_touched {};

    // See dateIsAutomatic()
    bool m_dateIsAutomatic {true};
};

} // namespace Flightlog
