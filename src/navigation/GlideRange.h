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

#pragma once

#include <QByteArray>
#include <QGeoCoordinate>

#include <vector>

#include "navigation/TerrainGrid.h"

namespace Navigation {

/*! \brief Area within gliding range of an aircraft (proof of concept)
 *
 *  The aircraft loses one metre of altitude per glideRatio metres flown. Turns
 *  cost nothing and there is no wind, so the aircraft may fly around terrain.
 *  A cell of a square grid around the position is reachable if a path leads
 *  there along which the aircraft stays more than marginAGL above the terrain.
 *  Dijkstra's algorithm finds the shortest such paths.
 *
 *  Terrain of unknown elevation is treated as an obstacle.
 */
class GlideRange
{
public:
    // Moves the terrain grid to the position; cellSize is the smallest size
    // of a cell, which grows in steps for large ranges
    GlideRange(const QGeoCoordinate& position, double altitudeAMSL, double glideRatio,
               double marginAGL, double cellSize, TerrainGrid& terrain);

    [[nodiscard]] bool isReachable(const QGeoCoordinate& coordinate) const;

    // The reachable cells as a GeoJSON FeatureCollection: the area as a
    // MultiPolygon, its boundary as a MultiLineString
    [[nodiscard]] QByteArray geoJSON() const;

private:
    GridFrame m_frame;
    std::vector<bool> m_reachable;
};

} // namespace Navigation
