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

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstdint>
#include <map>
#include <optional>

#include "navigation/GlideRangeGeoJSON.h"

using namespace Qt::Literals::StringLiterals;

namespace {

using Navigation::GlideRange;
using Navigation::GridFrame;

// In half cells of the grid, so that midpoints between cell centres are whole
struct Point
{
    int x;
    int y;

    auto operator<=>(const Point&) const = default;
};

struct Segment
{
    Point from;
    Point to;
};

using Ring = std::vector<Point>;


// Far finer than the cells and the blurred boundary on the map: 4 decimal
// places are about 11 m, and halve the GeoJSON compared to full precision
QJsonArray toJSON(const QGeoCoordinate& coordinate)
{
    auto rounded = [](double degrees) { return std::round(degrees * 1e4) / 1e4; };
    return {rounded(coordinate.longitude()), rounded(coordinate.latitude())};
}

QJsonArray toJSON(const GridFrame& frame, double x, double y)
{
    return toJSON(frame.coordinate(x, y));
}

QJsonArray toJSON(const GridFrame& frame, const Ring& ring)
{
    QJsonArray result;
    for (const auto& point : ring)
    {
        result.append(toJSON(frame, point.x / 2.0, point.y / 2.0));
    }
    return result;
}


// Marching squares over the cell centres: each square of four neighbouring
// cells contributes up to two segments of the boundary, between midpoints of
// its sides. Cells touching only diagonally stay apart.
namespace MarchingSquares {

enum Side : std::uint8_t { Bottom, Right, Top, Left };

// In half cells from the lower left corner of the square
constexpr std::array<Point, 4> midpoints {{{1, 0}, {2, 1}, {1, 2}, {0, 1}}};

// By case: bit 0 lower left, 1 lower right, 2 upper right, 3 upper left
const std::array<std::vector<std::pair<Side, Side>>, 16> segmentsByCase {{
    {}, {{Left, Bottom}}, {{Bottom, Right}}, {{Left, Right}},
    {{Right, Top}}, {{Left, Bottom}, {Right, Top}}, {{Bottom, Top}}, {{Left, Top}},
    {{Top, Left}}, {{Bottom, Top}}, {{Bottom, Right}, {Top, Left}}, {{Right, Top}},
    {{Left, Right}}, {{Bottom, Right}}, {{Left, Bottom}}, {}}};

// Of the square whose lower left corner is the cell x, y
int caseOf(const GlideRange& range, int x, int y)
{
    return (range.isCellReachable(x, y) ? 1 : 0) | (range.isCellReachable(x + 1, y) ? 2 : 0)
           | (range.isCellReachable(x + 1, y + 1) ? 4 : 0) | (range.isCellReachable(x, y + 1) ? 8 : 0);
}

Point midpointOf(int x, int y, Side side)
{
    return {(2 * x) + midpoints.at(side).x, (2 * y) + midpoints.at(side).y};
}

std::vector<Segment> boundarySegments(const GlideRange& range)
{
    std::vector<Segment> segments;
    for (int y = -1; y < range.frame().side; ++y)
    {
        for (int x = -1; x < range.frame().side; ++x)
        {
            for (const auto& [from, to] : segmentsByCase.at(caseOf(range, x, y)))
            {
                segments.push_back({midpointOf(x, y, from), midpointOf(x, y, to)});
            }
        }
    }
    return segments;
}

} // namespace MarchingSquares


// Each point ends exactly two segments, so the segments join into closed rings.
// Drawn as separate segments, a translucent line would darken where they overlap.
class RingBuilder
{
public:
    explicit RingBuilder(std::vector<Segment> segments)
        : m_segments(std::move(segments))
        , m_used(m_segments.size(), false)
    {
        for (size_t index = 0; index < m_segments.size(); ++index)
        {
            m_segmentsAt[m_segments[index].from].push_back(index);
            m_segmentsAt[m_segments[index].to].push_back(index);
        }
    }

    [[nodiscard]] std::vector<Ring> rings()
    {
        std::vector<Ring> result;
        for (size_t first = 0; first < m_segments.size(); ++first)
        {
            if (!m_used[first])
            {
                result.push_back(ringFrom(first));
            }
        }
        return result;
    }

private:
    [[nodiscard]] Ring ringFrom(size_t firstSegment)
    {
        m_used[firstSegment] = true;
        const Point start = m_segments[firstSegment].from;
        Point current = m_segments[firstSegment].to;
        Ring ring {start};
        while (current != start)
        {
            ring.push_back(current);
            const auto next = takeUnusedSegmentAt(current);
            if (!next)
            {
                break;
            }
            current = otherEnd(*next, current);
        }
        ring.push_back(start);
        return ring;
    }

    [[nodiscard]] std::optional<size_t> takeUnusedSegmentAt(const Point& point)
    {
        const auto& candidates = m_segmentsAt[point];
        const auto unused = std::ranges::find_if(candidates, [this](size_t index) { return !m_used[index]; });
        if (unused == candidates.end())
        {
            return std::nullopt;
        }
        m_used[*unused] = true;
        return *unused;
    }

    [[nodiscard]] Point otherEnd(size_t segment, const Point& end) const
    {
        return (m_segments[segment].from == end) ? m_segments[segment].to : m_segments[segment].from;
    }

    std::vector<Segment> m_segments;
    std::vector<bool> m_used;
    std::map<Point, std::vector<size_t>> m_segmentsAt;
};


QJsonArray boundaryLines(const GlideRange& range)
{
    QJsonArray lines;
    for (const auto& ring : RingBuilder(MarchingSquares::boundarySegments(range)).rings())
    {
        lines.append(toJSON(range.frame(), ring));
    }
    return lines;
}


QJsonArray rectangle(const GridFrame& frame, double west, double east, double south, double north)
{
    return {toJSON(frame, west, south), toJSON(frame, east, south), toJSON(frame, east, north),
            toJSON(frame, west, north), toJSON(frame, west, south)};
}

int endOfRun(const GlideRange& range, int x, int y)
{
    while (range.isCellReachable(x, y))
    {
        ++x;
    }
    return x;
}

// One rectangle per run of reachable cells in a row, for the fill
QJsonArray areaPolygons(const GlideRange& range)
{
    QJsonArray polygons;
    for (int y = 0; y < range.frame().side; ++y)
    {
        for (int x = 0; x < range.frame().side; ++x)
        {
            if (!range.isCellReachable(x, y))
            {
                continue;
            }
            const int first = x;
            x = endOfRun(range, x, y);
            polygons.append(QJsonArray {rectangle(range.frame(), first - 0.5, x - 0.5, y - 0.5, y + 0.5)});
        }
    }
    return polygons;
}


void appendFeature(QJsonArray& features, const QString& geometryType, const QJsonArray& coordinates)
{
    if (coordinates.isEmpty())
    {
        return;
    }
    features.append(QJsonObject {
        {u"type"_s, u"Feature"_s},
        {u"properties"_s, QJsonObject {}},
        {u"geometry"_s, QJsonObject {{u"type"_s, geometryType}, {u"coordinates"_s, coordinates}}}});
}

} // namespace


QByteArray Navigation::toGeoJSON(const GlideRange& range)
{
    QJsonArray features;
    appendFeature(features, u"MultiPolygon"_s, areaPolygons(range));
    appendFeature(features, u"MultiLineString"_s, boundaryLines(range));
    const QJsonObject collection {{u"type"_s, u"FeatureCollection"_s}, {u"features"_s, features}};
    return QJsonDocument(collection).toJson(QJsonDocument::Compact);
}
