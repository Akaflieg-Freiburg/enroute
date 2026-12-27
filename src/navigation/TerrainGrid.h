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

#include <QGeoCoordinate>

#include <functional>
#include <utility>
#include <vector>

namespace Navigation {

/*! \brief Square window of a global grid in latitude and longitude
 *
 *  Cells measure latitudeStep × longitudeStep degrees and are numbered from
 *  0° N, 0° E. The window holds the cells originX … originX + side − 1 and
 *  originY … originY + side − 1. Positions within the window are given in
 *  cells, fractional, with (0, 0) at the centre of its lower left cell.
 */
struct GridFrame
{
    double latitudeStep {0.0};
    double longitudeStep {0.0};
    int originX {0};
    int originY {0};
    int side {0};

    [[nodiscard]] QGeoCoordinate coordinate(double x, double y) const;
    [[nodiscard]] std::pair<double, double> cell(const QGeoCoordinate& coordinate) const;

    [[nodiscard]] bool contains(int x, int y) const { return (x >= 0) && (y >= 0) && (x < side) && (y < side); }
    [[nodiscard]] size_t index(int x, int y) const { return (static_cast<size_t>(y) * side) + x; }
    [[nodiscard]] size_t cellCount() const { return static_cast<size_t>(side) * side; }

    // Size of a cell in metres: the same north–south everywhere, east–west
    // shrinking towards the poles
    [[nodiscard]] double northSize() const;
    [[nodiscard]] double eastSize(int y) const;

    bool operator==(const GridFrame&) const = default;
};


/*! \brief Terrain elevations on a grid, kept between computations
 *
 *  Looking up the terrain is by far the most expensive part of a glide range.
 *  Between two computations the aircraft moves much less than the size of the
 *  window, so only cells new to the window are looked up. The grid is global,
 *  so that it stays valid however far the aircraft flies. It starts over when
 *  the cell size changes, or when its cells have become clearly non-square
 *  after a long flight north or south.
 */
class TerrainGrid
{
public:
    // Terrain elevation in metres AMSL at a coordinate, NaN if unknown
    using Elevation = std::function<double(const QGeoCoordinate&)>;

    // How far the cells may depart from square, east–west, before the grid
    // starts over; about 400 km north or south of where it started, at 50°
    static constexpr double maxDistortion = 0.1;

    explicit TerrainGrid(Elevation elevation);

    // Moves the window to the 2 × halfWidth + 1 cells around the cell nearest
    // to the position; cellSize is the size of a cell in metres
    void update(const QGeoCoordinate& position, double cellSize, int halfWidth);

    [[nodiscard]] const GridFrame& frame() const { return m_frame; }

    // Of a cell of the window
    [[nodiscard]] float elevation(int x, int y) const
    {
        return m_elevations[m_frame.index(x, y)];
    }

    // Cells looked up by the last update
    [[nodiscard]] size_t lookups() const { return m_lookups; }

private:
    [[nodiscard]] bool mustStartOver(const QGeoCoordinate& position, double cellSize) const;
    void startOver(const QGeoCoordinate& position, double cellSize);
    [[nodiscard]] GridFrame windowAround(const QGeoCoordinate& position, int halfWidth) const;
    [[nodiscard]] std::vector<float> elevationsOf(const GridFrame& window);
    void fillBlock(const GridFrame& window, int firstX, int firstY, int blockSize, std::vector<float>& elevations);
    [[nodiscard]] float elevationOf(const GridFrame& window, int x, int y);

    Elevation m_elevation;
    double m_cellSize {0.0};
    GridFrame m_frame;
    std::vector<float> m_elevations;
    size_t m_lookups {0};
};

} // namespace Navigation
