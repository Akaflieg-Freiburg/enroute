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

#include <QtMath>

#include <algorithm>
#include <cmath>

#include "navigation/TerrainGrid.h"

namespace {

constexpr double metersPerDegree = 6371000.0 * M_PI / 180.0;

} // namespace


QGeoCoordinate Navigation::GridFrame::coordinate(double x, double y) const
{
    return {(originY + y) * latitudeStep, (originX + x) * longitudeStep};
}


std::pair<double, double> Navigation::GridFrame::cell(const QGeoCoordinate& coordinate) const
{
    return {(coordinate.longitude() / longitudeStep) - originX, (coordinate.latitude() / latitudeStep) - originY};
}


double Navigation::GridFrame::northSize() const
{
    return latitudeStep * metersPerDegree;
}


double Navigation::GridFrame::eastSize(int y) const
{
    return longitudeStep * metersPerDegree * std::cos(qDegreesToRadians((originY + y) * latitudeStep));
}


Navigation::TerrainGrid::TerrainGrid(Elevation elevation)
    : m_elevation(std::move(elevation))
{
}


void Navigation::TerrainGrid::update(const QGeoCoordinate& position, double cellSize, int halfWidth)
{
    m_lookups = 0;
    const double eastSize = m_frame.longitudeStep * metersPerDegree * std::cos(qDegreesToRadians(position.latitude()));
    if ((cellSize != m_cellSize) || (std::abs((eastSize / cellSize) - 1.0) > maxDistortion))
    {
        m_cellSize = cellSize;
        m_frame = {cellSize / metersPerDegree,
                   cellSize / (metersPerDegree * std::cos(qDegreesToRadians(position.latitude()))), 0, 0, 0};
        m_elevations.clear();
    }

    GridFrame next = m_frame;
    next.originX = static_cast<int>(std::lround(position.longitude() / m_frame.longitudeStep)) - halfWidth;
    next.originY = static_cast<int>(std::lround(position.latitude() / m_frame.latitudeStep)) - halfWidth;
    next.side = (2 * halfWidth) + 1;
    if ((next.originX == m_frame.originX) && (next.originY == m_frame.originY) && (next.side == m_frame.side))
    {
        return;
    }

    // In blocks of about 12 km, smaller than a terrain tile (zoom 10, at least
    // 19 km wide up to 60° latitude), so that a block touches at most four tiles
    // and the terrain lookup does not decode the same tiles again for every row
    const int block = std::max(1, static_cast<int>(12000.0 / cellSize));
    std::vector<float> elevations(static_cast<size_t>(next.side) * next.side);
    for (int by = 0; by < next.side; by += block)
    {
        for (int bx = 0; bx < next.side; bx += block)
        {
            for (int wy = by; wy < std::min(by + block, next.side); ++wy)
            {
                for (int wx = bx; wx < std::min(bx + block, next.side); ++wx)
                {
                    const int oldX = next.originX + wx - m_frame.originX;
                    const int oldY = next.originY + wy - m_frame.originY;
                    auto& result = elevations[(static_cast<size_t>(wy) * next.side) + wx];
                    if ((oldX >= 0) && (oldY >= 0) && (oldX < m_frame.side) && (oldY < m_frame.side))
                    {
                        result = elevation(oldX, oldY);
                    }
                    else
                    {
                        result = static_cast<float>(m_elevation(next.coordinate(wx, wy)));
                        ++m_lookups;
                    }
                }
            }
        }
    }
    m_frame = next;
    m_elevations = std::move(elevations);
}
