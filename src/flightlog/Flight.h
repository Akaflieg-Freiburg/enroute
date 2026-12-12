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
#include <QGeoCoordinate>
#include <QQmlEngine>
#include <QUuid>

#include "navigation/Aircraft.h"
#include "units/Distance.h"

namespace Flightlog {

/*! \brief A single flight log entry
 *
 *  This class represents a single flight with departure/arrival airports,
 *  times, and optional metadata. It can compute the direct distance between
 *  departure and arrival, and the flight duration.
 */

class Flight
{
    Q_GADGET
    QML_VALUE_TYPE(flight)

    /*! \brief Identity of this flight entry, as a string without braces
     *
     *  The identity is unique and stable across sorting and edits. QML code
     *  identifies a flight by this string, in the format of
     *  FlightLog::displayedTrackUuid. The QUuid itself, see uuid(), is not a
     *  property: QML has no type for it, and it would be a second form of
     *  the same identity there.
     */
    Q_PROPERTY(QString uuidString READ uuidString)

    /*! \brief ICAO code of the departure airport */
    Q_PROPERTY(QString departureICAO READ departureICAO WRITE setDepartureICAO)

    /*! \brief ICAO code of the arrival airport */
    Q_PROPERTY(QString arrivalICAO READ arrivalICAO WRITE setArrivalICAO)

    /*! \brief Off-block time in UTC (optional) */
    Q_PROPERTY(QDateTime offBlockTime READ offBlockTime WRITE setOffBlockTime)

    /*! \brief Start (takeoff) time in UTC */
    Q_PROPERTY(QDateTime startTime READ startTime WRITE setStartTime)

    /*! \brief Landing time in UTC */
    Q_PROPERTY(QDateTime landingTime READ landingTime WRITE setLandingTime)

    /*! \brief On-block time in UTC (optional) */
    Q_PROPERTY(QDateTime onBlockTime READ onBlockTime WRITE setOnBlockTime)

    /*! \brief Pilot name (optional) */
    Q_PROPERTY(QString pilotName READ pilotName WRITE setPilotName)

    /*! \brief Aircraft callsign (e.g. D-KEBE, optional) */
    Q_PROPERTY(QString aircraftCallsign READ aircraftCallsign WRITE setAircraftCallsign)

    /*! \brief Free-text comments (optional) */
    Q_PROPERTY(QString comments READ comments WRITE setComments)

    /*! \brief Number of landings (touch-and-goes + final landing) */
    Q_PROPERTY(int landingCount READ landingCount WRITE setLandingCount)

    /*! \brief Whether this flight has a recorded track */
    Q_PROPERTY(bool hasTrack READ hasTrack)

public:
    /*! \brief Default constructor — generates a unique identity */
    Flight() : m_id(QUuid::createUuid()) {}

    /*! \brief Construct with a specific identity
     *
     *  Used when restoring a flight whose identity must be preserved, e.g.
     *  when reading a row back from a storage backend. Unlike the default
     *  constructor, this does not generate a fresh identity — except as a
     *  fallback if @p uuid is null.
     *
     *  @param uuid The identity to use
     */
    explicit Flight(const QUuid& uuid) : m_id(uuid.isNull() ? QUuid::createUuid() : uuid) {}

    //
    // Getters
    //

    /*! \brief Identity of this flight entry
     *
     *  @returns The identity; see the property uuidString
     */
    [[nodiscard]] auto uuid() const -> QUuid { return m_id; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property uuidString
     */
    [[nodiscard]] auto uuidString() const -> QString { return m_id.toString(QUuid::WithoutBraces); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property departureICAO
     */
    [[nodiscard]] auto departureICAO() const -> QString { return m_departureICAO; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property arrivalICAO
     */
    [[nodiscard]] auto arrivalICAO() const -> QString { return m_arrivalICAO; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property offBlockTime
     */
    [[nodiscard]] auto offBlockTime() const -> QDateTime { return m_offBlockTime; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property startTime
     */
    [[nodiscard]] auto startTime() const -> QDateTime { return m_startTime; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landingTime
     */
    [[nodiscard]] auto landingTime() const -> QDateTime { return m_landingTime; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property onBlockTime
     */
    [[nodiscard]] auto onBlockTime() const -> QDateTime { return m_onBlockTime; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property pilotName
     */
    [[nodiscard]] auto pilotName() const -> QString { return m_pilotName; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property aircraftCallsign
     */
    [[nodiscard]] auto aircraftCallsign() const -> QString { return m_aircraftCallsign; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property comments
     */
    [[nodiscard]] auto comments() const -> QString { return m_comments; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landingCount
     */
    [[nodiscard]] auto landingCount() const -> int { return m_landingCount; }

    /*! \brief Coordinate of the departure airport
     *
     *  @returns The departure airport coordinate, or an invalid coordinate if unknown
     */
    [[nodiscard]] auto departureCoordinate() const -> QGeoCoordinate { return m_departureCoordinate; }

    /*! \brief Coordinate of the arrival airport
     *
     *  @returns The arrival airport coordinate, or an invalid coordinate if unknown
     */
    [[nodiscard]] auto arrivalCoordinate() const -> QGeoCoordinate { return m_arrivalCoordinate; }

    /*! \brief Check if this flight has a recorded GPS track
     *
     *  @returns True if a track file is associated with this flight
     */
    [[nodiscard]] auto hasTrack() const -> bool { return !m_trackFile.isEmpty(); }

    /*! \brief Get the track file name
     *
     *  @returns The track file name (relative to tracks directory), or empty
     */
    [[nodiscard]] auto trackFile() const -> QString { return m_trackFile; }

    //
    // Setters
    //

    /*! \brief Setter function for property of the same name
     *
     *  The value is normalized, see normalizedAirfield().
     *
     *  @param icao Property departureICAO
     */
    void setDepartureICAO(const QString& icao) { m_departureICAO = normalizedAirfield(icao); }

    /*! \brief Setter function for property of the same name
     *
     *  The value is normalized, see normalizedAirfield().
     *
     *  @param icao Property arrivalICAO
     */
    void setArrivalICAO(const QString& icao) { m_arrivalICAO = normalizedAirfield(icao); }

    /*! \brief Setter function for property of the same name
     *
     *  The milliseconds of @p dt are dropped, see toTheSecond().
     *
     *  @param dt Property offBlockTime
     */
    void setOffBlockTime(const QDateTime& dt) { m_offBlockTime = toTheSecond(dt); }

    /*! \brief Setter function for property of the same name
     *
     *  The milliseconds of @p dt are dropped, see toTheSecond().
     *
     *  @param dt Property startTime
     */
    void setStartTime(const QDateTime& dt) { m_startTime = toTheSecond(dt); }

    /*! \brief Setter function for property of the same name
     *
     *  The milliseconds of @p dt are dropped, see toTheSecond().
     *
     *  @param dt Property landingTime
     */
    void setLandingTime(const QDateTime& dt) { m_landingTime = toTheSecond(dt); }

    /*! \brief Setter function for property of the same name
     *
     *  The milliseconds of @p dt are dropped, see toTheSecond().
     *
     *  @param dt Property onBlockTime
     */
    void setOnBlockTime(const QDateTime& dt) { m_onBlockTime = toTheSecond(dt); }

    /*! \brief Setter function for property of the same name
     *
     *  @param name Property pilotName
     */
    void setPilotName(const QString& name) { m_pilotName = name; }

    /*! \brief Setter function for property of the same name
     *
     *  @param callsign Property aircraftCallsign
     */
    void setAircraftCallsign(const QString& callsign) { m_aircraftCallsign = callsign; }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property comments
     */
    void setComments(const QString& text) { m_comments = text; }

    /*! \brief Setter function for property of the same name
     *
     *  @param count Property landingCount
     */
    void setLandingCount(int count) { m_landingCount = count; }

    /*! \brief Set departure coordinate
     *
     *  @param coord The departure airport coordinate
     */
    void setDepartureCoordinate(const QGeoCoordinate& coord) { m_departureCoordinate = coord; }

    /*! \brief Set arrival coordinate
     *
     *  @param coord The arrival airport coordinate
     */
    void setArrivalCoordinate(const QGeoCoordinate& coord) { m_arrivalCoordinate = coord; }

    /*! \brief Set the track file name
     *
     *  Rejects non-empty values containing a path separator ('/' or '\'),
     *  guarding against path traversal when this name is later combined
     *  with the tracks directory to build a file path (e.g. in
     *  FlightRecorder). Such a value is silently ignored, leaving the
     *  track file unchanged. An empty value is always accepted, since
     *  that's how callers clear a previously-set track file.
     *
     *  @param fileName The track file name (relative to tracks directory),
     *  or empty to clear it
     */
    void setTrackFile(const QString& fileName)
    {
        if (!fileName.isEmpty() && (fileName.contains(u'/') || fileName.contains(u'\\'))) {
            return;
        }
        m_trackFile = fileName;
    }

    //
    // Calculated properties
    //

    /*! \brief Direct distance between departure and arrival airports
     *
     *  @returns The distance, or an invalid distance if coordinates are unknown
     */
    [[nodiscard]] Q_INVOKABLE Units::Distance distance() const;

    /*! \brief Flight duration as a human-readable string (H:MM)
     *
     *  @returns The flight time string, or an empty string if times are invalid
     */
    [[nodiscard]] Q_INVOKABLE QString flightTime() const;
    /*! \brief Block time as a formatted string
     *
     *  Returns the block time (off-block to on-block) formatted as h:mm.
     *  Returns an empty string if either time is invalid or if block time is negative.
     *
     *  @returns Block time string, e.g. "1:23", or empty string
     */
    [[nodiscard]] Q_INVOKABLE QString blockTime() const;
    /*! \brief Flight duration in seconds
     *
     *  @returns The duration in seconds, or -1 if times are invalid
     */
    [[nodiscard]] Q_INVOKABLE qint64 flightTimeSeconds() const;

    /*! \brief Calculated values for display
     *
     *  @param aircraft Aircraft whose settings determine the unit of the
     *  distance
     *
     *  @returns Translated strings "Duration: …", "Block: …" and
     *  "Distance: …", each only if the value is known. The distance is
     *  omitted below 0.1 NM, as for a local flight.
     */
    [[nodiscard]] Q_INVOKABLE QStringList calculatedValues(const Navigation::Aircraft& aircraft) const;

    /*! \brief Date and times of the flight, for display in a list
     *
     *  The UTC date of the takeoff, the time of the takeoff and the time of
     *  the landing, as in "2026-11-25   10:15 – 11:40 UTC". A flight without
     *  landing time shows "--:--" in its place.
     *
     *  A landing on another UTC day than the takeoff is marked with a
     *  superscript day count, as in "23:30 – 00:30⁺¹". An earlier day ("⁻¹")
     *  is possible through a JSON import. The flight editor shows the same
     *  count with the date, as in "+1 Sat 22 Nov".
     *
     *  The text is the same in every language. The function is defined here
     *  and not in Flight.cpp, so that the unit tests can use it; see
     *  tests/CMakeLists.txt.
     *
     *  @returns The text, or an empty string if the takeoff time is unknown
     */
    [[nodiscard]] Q_INVOKABLE QString timeSummary() const
    {
        using namespace Qt::Literals::StringLiterals;

        if (!m_startTime.isValid()) {
            return {};
        }
        const auto takeoff = m_startTime.toUTC();

        auto landingText = u"--:--"_s;
        if (m_landingTime.isValid()) {
            const auto landing = m_landingTime.toUTC();
            landingText = landing.toString(u"HH:mm"_s);

            const auto days = takeoff.date().daysTo(landing.date());
            if (days != 0) {
                // The superscript characters "⁺", "⁻" and "⁰" … "⁹"
                static const auto superscriptDigits = u"⁰¹²³⁴⁵⁶⁷⁸⁹"_s;
                landingText += (days > 0) ? QChar(0x207A) : QChar(0x207B);
                const auto digits = QString::number(qAbs(days));
                for (const auto digit : digits) {
                    landingText += superscriptDigits[digit.digitValue()];
                }
            }
        }

        // U+2013 is the en dash
        return takeoff.toString(u"yyyy-MM-dd   HH:mm"_s) + u" – "_s + landingText + u" UTC"_s;
    }

    /*! \brief Suggests a name for exporting this flight
     *
     *  The UTC date of the takeoff and the airfields, as in
     *  "2026-11-25 KGTU-KEDC", without path and file extension. Airfields
     *  that are not known are left out, as is the date if the takeoff time
     *  is unknown. Characters that file systems reject are removed.
     *
     *  @returns Suggested file name. If no useful suggestion can be made,
     *  a translation of "Flight".
     */
    [[nodiscard]] Q_INVOKABLE QString suggestedFilename() const;

    /*! \brief Normalized airfield code or name
     *
     *  An airfield is given by its ICAO code or, if it has none, by its
     *  name. Codes are stored in upper case, so that they are found in the
     *  maps. Anything longer than a code is a name and is kept as entered.
     *  Leading and trailing white space is removed.
     *
     *  @param text Airfield code or name
     *
     *  @returns Normalized code or name
     */
    [[nodiscard]] static QString normalizedAirfield(const QString& text)
    {
        const auto trimmed = text.trimmed();
        return (trimmed.size() <= 4) ? trimmed.toUpper() : trimmed;
    }

    /*! \brief Comparison operator
     *
     *  Two flights are equal if they have the same identity and the same
     *  content. The identity is compared on purpose: QML does not store an
     *  assignment to a property of type flight if the new value equals the
     *  old one. If the identity were ignored, the property would keep the old
     *  flight, and with it the old identity, whenever a flight with the same
     *  content is assigned.
     *
     *  @param other Flight to compare with
     *  @returns True if both flights are equal
     */
    [[nodiscard]] auto operator==(const Flightlog::Flight& other) const -> bool;

    /*! \brief A time without its milliseconds
     *
     *  The four times of a flight are kept to the second. The flight log
     *  stores them in this precision (Qt::ISODate), and so do the exports. A
     *  flight then equals its stored copy, before and after a restart of the
     *  app. The automatic detection delivers times with milliseconds.
     *
     *  @param dt A time, in any time zone, or an invalid time
     *  @returns @p dt without its milliseconds, in the same time zone; an
     *  invalid @p dt is returned as it is
     */
    [[nodiscard]] static auto toTheSecond(const QDateTime& dt) -> QDateTime
    {
        if (!dt.isValid()) {
            return dt;
        }
        return dt.addMSecs(-dt.time().msec());
    }

private:
    QString m_departureICAO;
    QString m_arrivalICAO;
    QDateTime m_offBlockTime;
    QDateTime m_startTime;
    QDateTime m_landingTime;
    QDateTime m_onBlockTime;
    QString m_pilotName;
    QString m_aircraftCallsign;
    QString m_comments;
    int m_landingCount {0};
    QGeoCoordinate m_departureCoordinate;
    QGeoCoordinate m_arrivalCoordinate;
    QString m_trackFile;
    QUuid m_id;
};

} // namespace Flightlog
