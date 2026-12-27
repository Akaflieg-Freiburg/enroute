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

// Smaller than a terrain tile (zoom 10, at least 19 km wide up to 60°
// latitude), so that a block touches at most four tiles and the terrain lookup
// does not decode the same tiles again for every row
constexpr double blockLength = 12000.0;

double metersPerDegreeLongitude(double latitude)
{
    return metersPerDegree * std::cos(qDegreesToRadians(latitude));
}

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
    return longitudeStep * metersPerDegreeLongitude((originY + y) * latitudeStep);
}


Navigation::TerrainGrid::TerrainGrid(Elevation elevation)
    : m_elevation(std::move(elevation))
{
}


void Navigation::TerrainGrid::update(const QGeoCoordinate& position, double cellSize, int halfWidth)
{
    m_lookups = 0;
    if (mustStartOver(position, cellSize))
    {
        startOver(position, cellSize);
    }
    const GridFrame window = windowAround(position, halfWidth);
    if (window == m_frame)
    {
        return;
    }
    m_elevations = elevationsOf(window);
    m_frame = window;
}


bool Navigation::TerrainGrid::mustStartOver(const QGeoCoordinate& position, double cellSize) const
{
    const double eastSize = m_frame.longitudeStep * metersPerDegreeLongitude(position.latitude());
    return (cellSize != m_cellSize) || (std::abs((eastSize / cellSize) - 1.0) > maxDistortion);
}


void Navigation::TerrainGrid::startOver(const QGeoCoordinate& position, double cellSize)
{
    m_cellSize = cellSize;
    m_frame = {.latitudeStep = cellSize / metersPerDegree,
               .longitudeStep = cellSize / metersPerDegreeLongitude(position.latitude())};
    m_elevations.clear();
}


Navigation::GridFrame Navigation::TerrainGrid::windowAround(const QGeoCoordinate& position, int halfWidth) const
{
    GridFrame window = m_frame;
    window.originX = static_cast<int>(std::lround(position.longitude() / m_frame.longitudeStep)) - halfWidth;
    window.originY = static_cast<int>(std::lround(position.latitude() / m_frame.latitudeStep)) - halfWidth;
    window.side = (2 * halfWidth) + 1;
    return window;
}


std::vector<float> Navigation::TerrainGrid::elevationsOf(const GridFrame& window)
{
    const int blockSize = std::max(1, static_cast<int>(blockLength / m_cellSize));
    std::vector<float> elevations(window.cellCount());
    for (int firstY = 0; firstY < window.side; firstY += blockSize)
    {
        for (int firstX = 0; firstX < window.side; firstX += blockSize)
        {
            fillBlock(window, firstX, firstY, blockSize, elevations);
        }
    }
    return elevations;
}


void Navigation::TerrainGrid::fillBlock(const GridFrame& window, int firstX, int firstY, int blockSize,
                                        std::vector<float>& elevations)
{
    for (int y = firstY; y < std::min(firstY + blockSize, window.side); ++y)
    {
        for (int x = firstX; x < std::min(firstX + blockSize, window.side); ++x)
        {
            elevations[window.index(x, y)] = elevationOf(window, x, y);
        }
    }
}


float Navigation::TerrainGrid::elevationOf(const GridFrame& window, int x, int y)
{
    const int previousX = window.originX + x - m_frame.originX;
    const int previousY = window.originY + y - m_frame.originY;
    if (m_frame.contains(previousX, previousY))
    {
        return elevation(previousX, previousY);
    }
    ++m_lookups;
    return static_cast<float>(m_elevation(window.coordinate(x, y)));
}
