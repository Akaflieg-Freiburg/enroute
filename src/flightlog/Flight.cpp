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

#include <QCoreApplication>
#include <QRegularExpression>

#include "flightlog/Flight.h"

using namespace Qt::Literals::StringLiterals;


// Format a duration in seconds as "H:MM"; returns {} for negative values
static auto secsToHHMM(qint64 secs) -> QString
{
    if (secs < 0) {
        return {};
    }
    auto hours = secs / 3600;
    auto minutes = (secs % 3600) / 60;
    return u"%1:%2"_s.arg(hours).arg(minutes, 2, 10, QChar(u'0'));
}


auto Flightlog::Flight::distance() const -> Units::Distance
{
    if (!m_departureCoordinate.isValid() || !m_arrivalCoordinate.isValid()) {
        return {};
    }
    return Units::Distance::fromM(m_departureCoordinate.distanceTo(m_arrivalCoordinate));
}


auto Flightlog::Flight::flightTimeSeconds() const -> qint64
{
    if (!m_startTime.isValid() || !m_landingTime.isValid()) {
        return -1;
    }
    return m_startTime.secsTo(m_landingTime);
}


auto Flightlog::Flight::blockTime() const -> QString
{
    if (!m_offBlockTime.isValid() || !m_onBlockTime.isValid()) {
        return {};
    }
    return secsToHHMM(m_offBlockTime.secsTo(m_onBlockTime));
}


auto Flightlog::Flight::flightTime() const -> QString
{
    return secsToHHMM(flightTimeSeconds());
}


auto Flightlog::Flight::calculatedValues(const Navigation::Aircraft& aircraft) const -> QStringList
{
    QStringList result;
    const auto flight = flightTime();
    if (!flight.isEmpty()) {
        result << QCoreApplication::translate("Flightlog::Flight", "Duration: %1").arg(flight);
    }
    const auto block = blockTime();
    if (!block.isEmpty()) {
        result << QCoreApplication::translate("Flightlog::Flight", "Block: %1").arg(block);
    }
    const auto dist = distance();
    if (dist.isFinite() && (dist.toNM() >= 0.1)) {
        result << QCoreApplication::translate("Flightlog::Flight", "Distance: %1").arg(aircraft.horizontalDistanceToString(dist));
    }
    return result;
}


auto Flightlog::Flight::suggestedFilename() const -> QString
{
    QStringList airfields;
    for (const auto& airfield : {m_departureICAO, m_arrivalICAO}) {
        if (!airfield.trimmed().isEmpty()) {
            airfields << airfield.trimmed();
        }
    }

    QStringList parts;
    if (m_startTime.isValid()) {
        parts << m_startTime.toUTC().toString(u"yyyy-MM-dd"_s);
    }
    if (!airfields.isEmpty()) {
        parts << airfields.join(u'-');
    }

    // Remove characters that file systems reject
    static const QRegularExpression forbidden(u"[/\\\\:*?\"<>|\\x00-\\x1f]"_s);
    auto result = parts.join(u' ').remove(forbidden).simplified();
    if (result.isEmpty()) {
        return QCoreApplication::translate("Flightlog::Flight", "Flight");
    }
    return result;
}


auto Flightlog::Flight::normalizedAirfield(const QString& text) -> QString
{
    const auto trimmed = text.trimmed();
    return (trimmed.size() <= 4) ? trimmed.toUpper() : trimmed;
}


auto Flightlog::Flight::operator==(const Flightlog::Flight& other) const -> bool
{
    return m_id == other.m_id
        && m_departureICAO == other.m_departureICAO
        && m_arrivalICAO == other.m_arrivalICAO
        && m_offBlockTime == other.m_offBlockTime
        && m_startTime == other.m_startTime
        && m_landingTime == other.m_landingTime
        && m_onBlockTime == other.m_onBlockTime
        && m_pilotName == other.m_pilotName
        && m_aircraftCallsign == other.m_aircraftCallsign
        && m_comments == other.m_comments
        && m_landingCount == other.m_landingCount
        && m_trackFile == other.m_trackFile
        && m_departureCoordinate == other.m_departureCoordinate
        && m_arrivalCoordinate == other.m_arrivalCoordinate;
}



