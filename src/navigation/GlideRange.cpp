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

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtMath>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <map>
#include <queue>

#include "navigation/GlideRange.h"

using namespace Qt::Literals::StringLiterals;

namespace {

// Keeps the grid at most 401 × 401 cells; beyond that, the cells grow, in
// steps, so that the terrain grid can be reused during a climb or descent
constexpr int maxHalfWidth = 200;
constexpr double cellSizeStep = 1.25;

// Without the knight moves (±1, ±2), the range over flat terrain would be an
// octagon rather than a circle. A knight move crosses two cells on its way,
// which must be passable as well, or it would jump over narrow ridges.
struct Step { int dx; int dy; std::vector<std::pair<int, int>> crossed; };
const std::vector<Step>& steps()
{
    static const std::vector<Step> result = [] {
        std::vector<Step> s;
        for (int dx = -2; dx <= 2; ++dx)
        {
            for (int dy = -2; dy <= 2; ++dy)
            {
                if ((dx == 0) && (dy == 0))
                {
                    continue;
                }
                if ((std::abs(dx) == 2) && (std::abs(dy) != 1))
                {
                    continue;
                }
                if ((std::abs(dy) == 2) && (std::abs(dx) != 1))
                {
                    continue;
                }
                std::vector<std::pair<int, int>> crossed;
                if (std::abs(dx) == 2)
                {
                    crossed = {{dx / 2, 0}, {dx / 2, dy}};
                }
                else if (std::abs(dy) == 2)
                {
                    crossed = {{0, dy / 2}, {dx, dy / 2}};
                }
                s.push_back({dx, dy, crossed});
            }
        }
        return s;
    }();
    return result;
}

// Far finer than the cells and the blurred boundary on the map: 4 decimal
// places are about 11 m, and halve the GeoJSON compared to full precision
QJsonArray toJSON(const QGeoCoordinate& coordinate)
{
    auto rounded = [](double degrees) { return std::round(degrees * 1e4) / 1e4; };
    return {rounded(coordinate.longitude()), rounded(coordinate.latitude())};
}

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
    const double growth = std::ceil(std::log(radius / maxHalfWidth / cellSize) / std::log(cellSizeStep));
    const double gridCellSize = cellSize * std::pow(cellSizeStep, std::max(0.0, growth));
    // Cells may be up to maxDistortion narrower east–west than gridCellSize
    const int halfWidth = static_cast<int>(std::ceil(radius / (gridCellSize * (1.0 - TerrainGrid::maxDistortion))));
    terrain.update(position, gridCellSize, halfWidth);
    m_frame = terrain.frame();
    const int side = m_frame.side;
    const auto size = static_cast<size_t>(side) * static_cast<size_t>(side);
    auto elevation = [&](size_t index) {
        return terrain.elevation(static_cast<int>(index % side), static_cast<int>(index / side));
    };
    const double northSize = m_frame.northSize();
    std::vector<double> eastSize(side);
    for (int y = 0; y < side; ++y)
    {
        eastSize[y] = m_frame.eastSize(y);
    }

    // Comparisons with NaN are false, so unknown terrain is never passable
    auto passable = [&](size_t index, double distance) {
        return altitudeAMSL - (distance / glideRatio) - marginAGL > elevation(index);
    };

    m_reachable.assign(size, false);
    std::vector<double> distance(size, std::numeric_limits<double>::infinity());
    using Entry = std::pair<double, size_t>;
    std::priority_queue<Entry, std::vector<Entry>, std::greater<>> queue;

    // The aircraft is up to half a cell off the centre of its cell. Starting
    // there with that distance already flown errs on the safe side.
    const auto start = static_cast<size_t>((halfWidth * side) + halfWidth);
    const auto [x0, y0] = m_frame.cell(position);
    const double startDistance = std::hypot((x0 - halfWidth) * eastSize[halfWidth], (y0 - halfWidth) * northSize);
    if (!passable(start, startDistance))
    {
        return;
    }
    distance[start] = startDistance;
    queue.emplace(startDistance, start);

    while (!queue.empty())
    {
        const auto [dist, index] = queue.top();
        queue.pop();
        if (m_reachable[index])
        {
            continue;
        }
        m_reachable[index] = true;

        const int x = static_cast<int>(index % side);
        const int y = static_cast<int>(index / side);
        for (const auto& step : steps())
        {
            const int nx = x + step.dx;
            const int ny = y + step.dy;
            if ((nx < 0) || (ny < 0) || (nx >= side) || (ny >= side))
            {
                continue;
            }
            const auto next = static_cast<size_t>((ny * side) + nx);
            const double east = step.dx * (eastSize[y] + eastSize[ny]) / 2.0;
            const double nextDist = dist + std::hypot(east, step.dy * northSize);
            if (m_reachable[next] || (nextDist >= distance[next]) || !passable(next, nextDist))
            {
                continue;
            }
            // Checked at the arrival distance, which errs on the safe side
            auto crossable = [&](const std::pair<int, int>& offset) {
                return passable(static_cast<size_t>(((y + offset.second) * side) + x + offset.first), nextDist);
            };
            if (!std::ranges::all_of(step.crossed, crossable))
            {
                continue;
            }
            distance[next] = nextDist;
            queue.emplace(nextDist, next);
        }
    }
}


bool Navigation::GlideRange::isReachable(const QGeoCoordinate& coordinate) const
{
    if (m_reachable.empty() || !coordinate.isValid())
    {
        return false;
    }
    const auto [cx, cy] = m_frame.cell(coordinate);
    const int x = static_cast<int>(std::lround(cx));
    const int y = static_cast<int>(std::lround(cy));
    if ((x < 0) || (y < 0) || (x >= m_frame.side) || (y >= m_frame.side))
    {
        return false;
    }
    return m_reachable[(static_cast<size_t>(y) * m_frame.side) + x];
}


QByteArray Navigation::GlideRange::geoJSON() const
{
    // Marching squares over the cell centres: each square of four neighbouring
    // cells contributes up to two segments of the boundary, between midpoints
    // of its sides. Cells touching only diagonally stay apart.
    //
    // Sides of a square
    enum Side : std::uint8_t { Bottom, Right, Top, Left };
    // Their midpoints, in half cells from the lower left corner of the square
    static constexpr std::array<std::array<int, 2>, 4> midpoint {{{1, 0}, {2, 1}, {1, 2}, {0, 1}}};
    // Segments by case: bit 0 lower left, 1 lower right, 2 upper right, 3 upper left
    static const std::array<std::vector<std::pair<Side, Side>>, 16> cases {{
        {}, {{Left, Bottom}}, {{Bottom, Right}}, {{Left, Right}},
        {{Right, Top}}, {{Left, Bottom}, {Right, Top}}, {{Bottom, Top}}, {{Left, Top}},
        {{Top, Left}}, {{Bottom, Top}}, {{Bottom, Right}, {Top, Left}}, {{Right, Top}},
        {{Left, Right}}, {{Bottom, Right}}, {{Left, Bottom}}, {}}};

    const int side = m_reachable.empty() ? 0 : m_frame.side;
    auto reachable = [&](int x, int y) {
        return (x >= 0) && (y >= 0) && (x < side) && (y < side) && m_reachable[(y * side) + x];
    };

    // Points in half cells of the grid
    using Point = std::pair<int, int>;
    std::vector<std::pair<Point, Point>> segments;
    std::map<Point, std::vector<size_t>> segmentsAt;
    for (int y = -1; y < side; ++y)
    {
        for (int x = -1; x < side; ++x)
        {
            const int index = (reachable(x, y) ? 1 : 0) | (reachable(x + 1, y) ? 2 : 0)
                              | (reachable(x + 1, y + 1) ? 4 : 0) | (reachable(x, y + 1) ? 8 : 0);
            for (const auto& [from, to] : cases.at(index))
            {
                const Point a {(2 * x) + midpoint.at(from)[0], (2 * y) + midpoint.at(from)[1]};
                const Point b {(2 * x) + midpoint.at(to)[0], (2 * y) + midpoint.at(to)[1]};
                segmentsAt[a].push_back(segments.size());
                segmentsAt[b].push_back(segments.size());
                segments.emplace_back(a, b);
            }
        }
    }

    // Each point ends exactly two segments, so the segments join into closed
    // rings. Drawn as separate segments, a translucent line would darken where
    // they overlap.
    auto pointJSON = [&](const Point& p) {
        const auto c = m_frame.coordinate(p.first / 2.0, p.second / 2.0);
        return toJSON(c);
    };
    QJsonArray lines;
    std::vector<bool> used(segments.size(), false);
    for (size_t first = 0; first < segments.size(); ++first)
    {
        if (used[first])
        {
            continue;
        }
        used[first] = true;
        const Point start = segments[first].first;
        Point current = segments[first].second;
        QJsonArray ring {pointJSON(start)};
        while (current != start)
        {
            ring.append(pointJSON(current));
            const auto& candidates = segmentsAt[current];
            const auto next = std::ranges::find_if(candidates, [&](size_t i) { return !used[i]; });
            if (next == candidates.end())
            {
                break;
            }
            used[*next] = true;
            current = (segments[*next].first == current) ? segments[*next].second : segments[*next].first;
        }
        ring.append(pointJSON(start));
        lines.append(ring);
    }

    // The area for a fill: one rectangle per run of reachable cells in a row
    QJsonArray polygons;
    for (int y = 0; y < side; ++y)
    {
        int x = 0;
        while (x < side)
        {
            if (!reachable(x, y))
            {
                ++x;
                continue;
            }
            const int first = x;
            while (reachable(x, y))
            {
                ++x;
            }
            const double west = first - 0.5;
            const double east = x - 0.5;
            const double south = y - 0.5;
            const double north = y + 0.5;

            QJsonArray ring;
            for (const auto& [e, n] : {std::pair{west, south}, {east, south}, {east, north}, {west, north}, {west, south}})
            {
                const auto c = m_frame.coordinate(e, n);
                ring.append(toJSON(c));
            }
            polygons.append(QJsonArray{ring});
        }
    }

    QJsonArray features;
    auto addFeature = [&features](const QString& type, const QJsonArray& coordinates) {
        if (coordinates.isEmpty())
        {
            return;
        }
        features.append(QJsonObject{
            {u"type"_s, u"Feature"_s},
            {u"properties"_s, QJsonObject{}},
            {u"geometry"_s, QJsonObject{{u"type"_s, type}, {u"coordinates"_s, coordinates}}}});
    };
    addFeature(u"MultiPolygon"_s, polygons);
    addFeature(u"MultiLineString"_s, lines);
    const QJsonObject collection{{u"type"_s, u"FeatureCollection"_s}, {u"features"_s, features}};
    return QJsonDocument(collection).toJson(QJsonDocument::Compact);
}
