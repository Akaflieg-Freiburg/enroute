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
#include <functional>
#include <limits>
#include <queue>

#include "navigation/GlideRange.h"

namespace {

using Navigation::GridFrame;
using Navigation::TerrainGrid;

// Keeps the grid at most 401 × 401 cells; beyond that, the cells grow, in
// steps, so that the terrain grid can be reused during a climb or descent
constexpr int maxHalfWidth = 200;
constexpr double cellSizeStep = 1.25;

struct Cell
{
    int x;
    int y;
};

struct Step
{
    int dx;
    int dy;
    std::vector<Cell> crossedCells;
};

// Steps to the 8 neighbours, and 2 cells one way and 1 cell sideways. Without
// the latter, the range over flat terrain would be an octagon rather than a
// circle. They cross two cells, which must be passable as well, or the
// aircraft would jump over narrow ridges.
const std::vector<Step>& steps()
{
    static const std::vector<Step> allSteps = [] {
        std::vector<Step> result;
        for (int dx = -1; dx <= 1; ++dx)
        {
            for (int dy = -1; dy <= 1; ++dy)
            {
                if ((dx != 0) || (dy != 0))
                {
                    result.push_back({dx, dy, {}});
                }
            }
        }
        for (const int sideways : {-1, 1})
        {
            for (const int ahead : {-2, 2})
            {
                result.push_back({sideways, ahead, {{0, ahead / 2}, {sideways, ahead / 2}}});
                result.push_back({ahead, sideways, {{ahead / 2, 0}, {ahead / 2, sideways}}});
            }
        }
        return result;
    }();
    return allSteps;
}

double gridCellSize(double radius, double smallestCellSize)
{
    const double growthSteps = std::ceil(std::log(radius / maxHalfWidth / smallestCellSize) / std::log(cellSizeStep));
    return smallestCellSize * std::pow(cellSizeStep, std::max(0.0, growthSteps));
}

// Cells may be up to maxDistortion narrower east–west than their size
int gridHalfWidth(double radius, double cellSize)
{
    return static_cast<int>(std::ceil(radius / (cellSize * (1.0 - TerrainGrid::maxDistortion))));
}

// The aircraft is up to half a cell off the centre of its cell. Starting there
// with that distance already flown errs on the safe side.
double distanceFromCellCentre(const GridFrame& frame, const QGeoCoordinate& position, Cell cell)
{
    const auto [x, y] = frame.cell(position);
    return std::hypot((x - cell.x) * frame.eastSize(cell.y), (y - cell.y) * frame.northSize());
}


// Dijkstra's algorithm: shortest paths over the terrain grid that stay above
// the terrain, in metres flown
class GlidePathSearch
{
public:
    GlidePathSearch(const TerrainGrid& terrain, double altitudeAMSL, double glideRatio, double marginAGL)
        : m_terrain(terrain)
        , m_frame(terrain.frame())
        , m_altitudeAMSL(altitudeAMSL)
        , m_glideRatio(glideRatio)
        , m_marginAGL(marginAGL)
        , m_northSize(m_frame.northSize())
        , m_distances(m_frame.cellCount(), std::numeric_limits<double>::infinity())
        , m_reachable(m_frame.cellCount(), false)
    {
        for (int y = 0; y < m_frame.side; ++y)
        {
            m_eastSizes.push_back(m_frame.eastSize(y));
        }
    }

    [[nodiscard]] std::vector<bool> reachableCells(Cell start, double distanceFlown)
    {
        if (clearsTerrain(start, distanceFlown))
        {
            enqueue(start, distanceFlown);
        }
        while (!m_queue.empty())
        {
            const auto [distance, cell] = m_queue.top();
            m_queue.pop();
            visit(cell, distance);
        }
        return std::move(m_reachable);
    }

private:
    struct Candidate
    {
        double distance;
        Cell cell;

        bool operator>(const Candidate& other) const { return distance > other.distance; }
    };

    void enqueue(Cell cell, double distance)
    {
        m_distances[m_frame.index(cell.x, cell.y)] = distance;
        m_queue.push({distance, cell});
    }

    void visit(Cell cell, double distance)
    {
        const auto index = m_frame.index(cell.x, cell.y);
        if (m_reachable[index])
        {
            return;
        }
        m_reachable[index] = true;
        for (const auto& step : steps())
        {
            tryStep(cell, distance, step);
        }
    }

    void tryStep(Cell from, double distance, const Step& step)
    {
        const Cell to {from.x + step.dx, from.y + step.dy};
        if (!m_frame.contains(to.x, to.y))
        {
            return;
        }
        const auto index = m_frame.index(to.x, to.y);
        const double arrivalDistance = distance + stepLength(from, step);
        if (m_reachable[index] || (arrivalDistance >= m_distances[index]) || !canTake(from, step, arrivalDistance))
        {
            return;
        }
        enqueue(to, arrivalDistance);
    }

    [[nodiscard]] double stepLength(Cell from, const Step& step) const
    {
        const double east = step.dx * (m_eastSizes[from.y] + m_eastSizes[from.y + step.dy]) / 2.0;
        return std::hypot(east, step.dy * m_northSize);
    }

    // Checked at the arrival distance, which errs on the safe side
    [[nodiscard]] bool canTake(Cell from, const Step& step, double arrivalDistance) const
    {
        const auto clears = [&](Cell offset) {
            return clearsTerrain({from.x + offset.x, from.y + offset.y}, arrivalDistance);
        };
        return clears({step.dx, step.dy}) && std::ranges::all_of(step.crossedCells, clears);
    }

    // Comparisons with NaN are false, so unknown terrain is never cleared
    [[nodiscard]] bool clearsTerrain(Cell cell, double distance) const
    {
        const double altitude = m_altitudeAMSL - (distance / m_glideRatio);
        return altitude - m_marginAGL > m_terrain.elevation(cell.x, cell.y);
    }

    const TerrainGrid& m_terrain;
    const GridFrame m_frame;
    const double m_altitudeAMSL;
    const double m_glideRatio;
    const double m_marginAGL;
    const double m_northSize;
    std::vector<double> m_eastSizes;
    std::vector<double> m_distances;
    std::vector<bool> m_reachable;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<>> m_queue;
};

} // namespace


Navigation::GlideRange::GlideRange(const QGeoCoordinate& position, double altitudeAMSL, double glideRatio,
                                   double marginAGL, double cellSize, TerrainGrid& terrain)
{
    if (!position.isValid() || !std::isfinite(altitudeAMSL) || !(glideRatio > 0.0) || !(cellSize > 0.0))
    {
        return;
    }

    // Terrain below sea level is rare enough to be ignored when sizing the grid
    const double radius = std::max(0.0, (altitudeAMSL - marginAGL) * glideRatio);
    const double size = gridCellSize(radius, cellSize);
    const int halfWidth = gridHalfWidth(radius, size);
    terrain.update(position, size, halfWidth);
    m_frame = terrain.frame();

    const Cell centre {halfWidth, halfWidth};
    GlidePathSearch search(terrain, altitudeAMSL, glideRatio, marginAGL);
    m_reachable = search.reachableCells(centre, distanceFromCellCentre(m_frame, position, centre));
}


bool Navigation::GlideRange::isReachable(const QGeoCoordinate& coordinate) const
{
    if (m_reachable.empty() || !coordinate.isValid())
    {
        return false;
    }
    const auto [x, y] = m_frame.cell(coordinate);
    return isCellReachable(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(y)));
}


bool Navigation::GlideRange::isCellReachable(int x, int y) const
{
    return !m_reachable.empty() && m_frame.contains(x, y) && m_reachable[m_frame.index(x, y)];
}
