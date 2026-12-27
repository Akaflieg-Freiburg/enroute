/***************************************************************************
 *   Copyright (C) 2026 by Simon Schneider                                 *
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

#include <algorithm>
#include <cmath>

#include "GeoMapProvider.h"
#include "GlobalObject.h"
#include "navigation/GlideRange.h"
#include "navigation/GlideRangeGeoJSON.h"
#include "ui/GlideRangeOverlay.h"

namespace {

// Fixed for the proof of concept: a typical glider, and a safe arrival height
constexpr double glideRatio = 12.0;
constexpr double marginAGL = 150.0;
constexpr double cellSize = 250.0;

// Follows every position fix, but computes at most once per second
constexpr qint64 minimumInterval = 1000;

} // namespace


GlideRangeOverlay::GlideRangeOverlay(QObject* parent)
    : QObject(parent)
    , m_terrain([](const QGeoCoordinate& coordinate) {
        return GlobalObject::geoMapProvider()->terrainElevationAMSL(coordinate).toM();
    })
{
    m_throttle.setSingleShot(true);
    connect(&m_throttle, &QTimer::timeout, this, &GlideRangeOverlay::compute);
}


void GlideRangeOverlay::setPosition(const QGeoCoordinate& position)
{
    if (position == m_position)
    {
        return;
    }
    m_position = position;
    scheduleComputation();
}


void GlideRangeOverlay::setAltitudeAMSL(double altitudeAMSL)
{
    // NaN on the ground compares unequal to itself
    if ((altitudeAMSL == m_altitudeAMSL) || (std::isnan(altitudeAMSL) && std::isnan(m_altitudeAMSL)))
    {
        return;
    }
    m_altitudeAMSL = altitudeAMSL;
    scheduleComputation();
}


void GlideRangeOverlay::scheduleComputation()
{
    // A pending computation will use the latest values. Otherwise compute once
    // the minimum interval since the last computation has passed, at the
    // earliest in the next pass of the event loop, so that position and
    // altitude of the same fix end up in one computation.
    if (m_throttle.isActive())
    {
        return;
    }
    const auto remaining = m_sinceComputation.isValid() ? minimumInterval - m_sinceComputation.elapsed() : 0;
    m_throttle.start(static_cast<int>(std::max<qint64>(0, remaining)));
}


void GlideRangeOverlay::compute()
{
    m_sinceComputation.start();

    const Navigation::GlideRange range(m_position, m_altitudeAMSL, glideRatio, marginAGL, cellSize, m_terrain);
    m_geoJSON = Navigation::toGeoJSON(range);
    qDebug() << "GlideRange PoC:" << m_sinceComputation.elapsed() << "ms," << m_terrain.lookups()
             << "terrain lookups," << m_geoJSON.size() << "bytes of GeoJSON";
    emit geoJSONChanged();
}
