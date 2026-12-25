/***************************************************************************
 *   Copyright (C) 2023-2024 by Stefan Kebekus                             *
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
#include <QGeoCircle>
#include <QQmlEngine>

#include "units/Distance.h"

namespace NOTAM {

/*! \brief This extremely simple class holds a the data item of a NOTAM */

class NOTAM {
    Q_GADGET
    QML_VALUE_TYPE(notam)

    friend QDataStream& operator<<(QDataStream& stream, const NOTAM& notam);
    friend QDataStream& operator>>(QDataStream& stream, NOTAM& notam);

public:
    /*! \brief Constructs an invalid NOTAM */
    NOTAM() = default;

    /*! \brief Constructs a NOTAM from GeoJSON data, as provided by the FAA
     *
     *  @param jsonObject JSON object, as provided by the FAA
     */
    explicit NOTAM(const QJsonObject& jsonObject);


    //
    // Properties
    //

    /*! \brief Account of the office that issued this NOTAM, as given by the FAA */
    Q_PROPERTY(QString accountId READ accountId CONSTANT)

    /*! \brief Flight Information Region of this NOTAM */
    Q_PROPERTY(QString affectedFIR READ affectedFIR CONSTANT)

    /*! \brief Cancels other NOTAM
     *
     *  If this is a cancel notam, then this property holds the number of the
     *  notam that is to be cancelled. Otherwise, this property holds an empty
     *  string.
     */
    Q_PROPERTY(QString cancels READ cancels CONSTANT)

    /*! \brief Coordinates of the NOTAM */
    Q_PROPERTY(QGeoCoordinate coordinate READ coordinate CONSTANT)

    /*! \brief Effective end of the NOTAM, if date is given
     *
     *  If the effectiveEnd field of the NOTAM specified a precise date/time,
     *  then this time is found here. If not, the property contains an invalid
     *  QDateTime.
     */
    Q_PROPERTY(QDateTime effectiveEnd READ effectiveEnd CONSTANT)

    /*! \brief Effective start of the NOTAM, if date is given
     *
     *  If the effectiveStart field of the NOTAM specified a precise date/time,
     *  then this time is found here. If not, the property contains an invalid
     *  QDateTime.
     */
    Q_PROPERTY(QDateTime effectiveStart READ effectiveStart CONSTANT)

    /*! \brief Waypoint in GeoJSON format */
    Q_PROPERTY(QJsonObject GeoJSON READ GeoJSON CONSTANT)

    /*! \brief ICAO location of this NOTAM */
    Q_PROPERTY(QString icaoLocation READ icaoLocation CONSTANT)

    /*! \brief Identifier of this NOTAM
     *
     *  NOTAM numbers are unique only per issuing office. This string combines
     *  the number with the accountId. Should the accountId be empty, then the
     *  icaoLocation is used in its place. Use this property, and not the
     *  number, to refer to a NOTAM.
     */
    Q_PROPERTY(QString identifier READ identifier CONSTANT)

    /*! \brief Validity of this NOTAM */
    Q_PROPERTY(bool isValid READ isValid CONSTANT)

    /*! \brief Number of this NOTAM
     *
     *  The number is unique only per issuing office, see identifier.
     */
    Q_PROPERTY(QString number READ number CONSTANT)

    /*! \brief Region where this NOTAM is valid */
    Q_PROPERTY(QGeoCircle region READ region CONSTANT)

    /*! \brief Section title
     *
     *  This member can be set as desired, to allow for section titles
     *  when displaying NOTAMs in a QML ListView.
     */
    Q_PROPERTY(QString sectionTitle MEMBER m_sectionTitle)

    /*! \brief Plain text of the NOTAM
     *
     *  Unlike richText(), this is the raw text without any markup, which makes
     *  it suitable for filtering.
     */
    Q_PROPERTY(QString text READ text CONSTANT)

    /*! \brief Traffic entry of the NOTAM */
    Q_PROPERTY(QString traffic READ traffic CONSTANT)


    //
    // Getter Methods
    //

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property accountId
     */
    Q_REQUIRED_RESULT QString accountId() const { return m_accountId; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property affectedFIR
     */
    Q_REQUIRED_RESULT QString affectedFIR() const { return m_affectedFIR; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property cancels
     */
    Q_REQUIRED_RESULT QString cancels() const;

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property coordinate
     */
    Q_REQUIRED_RESULT QGeoCoordinate coordinate() const { return m_coordinate; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property effectiveEnd
     */
    Q_REQUIRED_RESULT QDateTime effectiveEnd() const { return m_effectiveEnd; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property effectiveStart
     */
    Q_REQUIRED_RESULT QDateTime effectiveStart() const { return m_effectiveStart; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property GeoJSON
     */
    Q_REQUIRED_RESULT QJsonObject GeoJSON() const;

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property icaoLocation
     */
    Q_REQUIRED_RESULT QString icaoLocation() const { return m_icaoLocation; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property identifier
     */
    Q_REQUIRED_RESULT QString identifier() const { return identifierForNumber(m_number); }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property isValid
     */
    Q_REQUIRED_RESULT bool isValid() const;

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property number
     */
    Q_REQUIRED_RESULT QString number() const { return m_number; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property region
     */
    Q_REQUIRED_RESULT QGeoCircle region() const { return m_region; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property text
     */
    Q_REQUIRED_RESULT QString text() const { return m_text; }

    /*! \brief Getter function for the property with the same name
     *
     *  @returns Property traffic
     */
    Q_REQUIRED_RESULT QString traffic() const { return m_traffic; }



    //
    // Methods
    //

    /*! \brief Identifier of the NOTAM that is cancelled by this one
     *
     *  @returns If this is a cancel notam, the identifier of the notam that is
     *  to be cancelled. Otherwise, an empty string.
     */
    Q_REQUIRED_RESULT QString cancelledIdentifier() const;

    /*! \brief Category of this NOTAM for map icon selection
     *
     *  Returns a category string based on the ICAO Q-code (selectionCode).
     *  See ICAO Doc 8400, Chapter 7.
     *  Possible values: "NOTAM" (default), "NOTAM-PJE" (parachute jumping),
     *  "NOTAM-OBST" (obstacle), "NOTAM-UAS" (unmanned aircraft / model flying),
     *  "NOTAM-RA" (restricted/prohibited/danger area).
     *
     *  @returns Category string for sprite selection
     */
    Q_REQUIRED_RESULT QString category() const;

    /*! \brief Comparison
     *
     *  @param rhs Right hand side of the comparison
     *
     *  @returns True on equality.
     */
    Q_REQUIRED_RESULT [[nodiscard]] Q_INVOKABLE bool operator==(const NOTAM& rhs) const = default;

    /*! \brief Check if this NOTAM and another one are copies of each other
     *
     *  The FAA delivers one copy of a NOTAM for each FIR concerned. The copies
     *  differ in their icaoLocation. Usually, they agree in their identifier.
     *  Occasionally, offices issue the same NOTAM under different accounts;
     *  these copies agree in number, text, coordinate and effective times.
     *
     *  @param other Other NOTAM
     *
     *  @returns True if the two NOTAMs are copies of each other
     */
    Q_REQUIRED_RESULT bool isCopyOf(const NOTAM& other) const;

    /*! \brief Check if effectiveEnd is valid and earlier than currentTime
     *
     *  @return True if effectiveEnd is valid and earlier than currentTime
     */
    Q_REQUIRED_RESULT bool isOutdated() const
    {
        return m_effectiveEnd.isValid() && (m_effectiveEnd < QDateTime::currentDateTimeUtc());
    }

    /*! \brief Rich text description of the NOTAM
     *
     *  The description changes with time (e.g. when passing the effective
     *  start date of the NOTAM). Both inputs are explicit parameters, so that
     *  QML bindings depend on them properly.
     *
     *  @param expandAbbreviations If true, common NOTAM contractions are
     *  expanded to plain words; see GlobalSettings::expandNotamAbbreviations
     *
     *  @param now The current time
     *
     *  @return HTML string
     */
    Q_REQUIRED_RESULT Q_INVOKABLE QString richText(bool expandAbbreviations, const QDateTime& now) const;

    /*! \brief Update section title according to the current time
     *
     *  This method uses the current time to set the NOTAM's section title to
     *  one of "Marked as read", "Current", "Next 24h", "Next 90 days", "> 90
     *  days" or "NOTAM".
     */
    void updateSectionTitle();

private:
    /* Identifier of the NOTAM with the given number, issued by the same office as this one */
    Q_REQUIRED_RESULT QString identifierForNumber(const QString& number) const;

    /* NOTAM members, as described by the FAA */
    QString         m_accountId;
    QString         m_affectedFIR;
    QGeoCoordinate  m_coordinate;
    QString         m_effectiveEndString;
    QString         m_effectiveStartString;
    QString         m_icaoLocation;
    QString         m_maximumFL;
    QString         m_minimumFL;
    QString         m_number;
    Units::Distance m_radius;
    QString         m_sectionTitle;
    QString         m_schedule;
    QString         m_selectionCode;
    QString         m_text;
    QString         m_traffic;

    /* Derivative data, obtained from the FAA notam members above */
    QDateTime       m_effectiveEnd;
    QDateTime       m_effectiveStart;
    QGeoCircle      m_region;
};


/*! \brief Read coordinate in NOTAM format
 *
 *  This method converts a string with a coordinate description into a
 *  QGeoCoordinate. The string must be exactly 11 characters long and adhere to
 *  the following format:
 *
 *  AABBCDDDEEF
 *
 *  - AA:  Degrees of latitude
 *  - BB:  Minutes of latitude
 *  - C:   'N' or 'S'
 *  - DDD: Degrees of longitude
 *  - EE:  Minutes of longitude
 *  - F:   'E' or 'W'
 *
 *  @param string String of the form
 *
 *  @returns Interpreted QGeoCoordinate, or an invalid coordinate on error
 *
 */
QGeoCoordinate interpretNOTAMCoordinates(const QString& string);

/*! \brief Serialization
 *
 *  There is no checks for errors of any kind.
 */
QDataStream& operator<<(QDataStream& stream, const NOTAM& notam);

/*! \brief Deserialization
 *
 *  There is no checks for errors of any kind.
 */
QDataStream& operator>>(QDataStream& stream, NOTAM& notam);

} // namespace NOTAM

// Declare meta types
Q_DECLARE_METATYPE(NOTAM::NOTAM)
