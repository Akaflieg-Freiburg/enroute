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
#include <QTest>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>

#include "navigation/GlideRange.h"
#include "navigation/GlideRangeGeoJSON.h"

using namespace Qt::Literals::StringLiterals;
using Navigation::GlideRange;
using Navigation::TerrainGrid;

/* Tests for GlideRange, TerrainGrid and the GeoJSON, on synthetic terrain
 *
 * Every test starts at 1150 m AMSL with a glide ratio of 10 and a margin of
 * 150 m, so that over terrain at sea level the range is 10 km.
 */

namespace {

const QGeoCoordinate center(48.0, 8.0);
constexpr double altitude = 1150.0;
constexpr double glideRatio = 10.0;
constexpr double margin = 150.0;
constexpr double cellSize = 250.0;

QGeoCoordinate at(double east, double north)
{
    return center.atDistanceAndAzimuth(std::hypot(east, north), qRadiansToDegrees(std::atan2(east, north)));
}

// Terrain given as a function of metres east and north of the centre
TerrainGrid::Elevation terrain(const std::function<double(double, double)>& height)
{
    return [height](const QGeoCoordinate& c) {
        const double d = center.distanceTo(c);
        const double az = qDegreesToRadians(center.azimuthTo(c));
        return height(d * std::sin(az), d * std::cos(az));
    };
}

// Walls too high to overfly. Their edges lie between the centres of the cells,
// where rounding cannot move them by a cell.

// 500 m thick and 6 km long, 3 km east of the centre
bool isWall(double east, double north)
{
    return (east >= 3100.0) && (east <= 3600.0) && (std::abs(north) <= 3100.0);
}

// One cell thick and too long to fly around
bool isThinRidge(double east, double)
{
    return (east >= 3100.0) && (east <= 3350.0);
}

// A range on a fresh terrain grid
GlideRange glideRange(double altitudeAMSL, const TerrainGrid::Elevation& elevation)
{
    TerrainGrid grid(elevation);
    return {center, altitudeAMSL, glideRatio, margin, cellSize, grid};
}

TerrainGrid::Elevation flat()
{
    return terrain([](double, double) { return 0.0; });
}

} // namespace


class tst_GlideRange : public QObject
{
    Q_OBJECT

private slots:
    void flatTerrainGivesCircle()
    {
        const auto range = glideRange(altitude, flat());
        for (int azimuth = 0; azimuth < 360; azimuth += 15)
        {
            QVERIFY2(range.isReachable(center.atDistanceAndAzimuth(9500.0, azimuth)), qPrintable(u"azimuth %1"_s.arg(azimuth)));
            QVERIFY2(!range.isReachable(center.atDistanceAndAzimuth(10500.0, azimuth)), qPrintable(u"azimuth %1"_s.arg(azimuth)));
        }
        QVERIFY(Navigation::toGeoJSON(range).contains("MultiPolygon"));

        // The boundary is one closed ring
        const auto features = QJsonDocument::fromJson(Navigation::toGeoJSON(range))[u"features"_s].toArray();
        const auto lines = std::ranges::find_if(features, [](const QJsonValue& f) {
            return f[u"geometry"_s][u"type"_s] == u"MultiLineString"_s;
        });
        QVERIFY(lines != features.end());
        const auto rings = (*lines)[u"geometry"_s][u"coordinates"_s].toArray();
        QCOMPARE(rings.size(), 1);
        QVERIFY(rings[0].toArray().size() > 100);
        QCOMPARE(rings[0].toArray().first(), rings[0].toArray().last());
    }

    void wallIsFlownAround()
    {
        const auto range = glideRange(altitude, terrain([](double east, double north) { return isWall(east, north) ? 5000.0 : 0.0; }));
        QVERIFY(!range.isReachable(at(3350.0, 0.0)));  // on the wall
        QVERIFY(range.isReachable(at(5000.0, 0.0)));   // behind the wall, around its end: about 8.5 km
        QVERIFY(!range.isReachable(at(9000.0, 0.0)));  // behind the wall, around its end: about 11 km
        QVERIFY(range.isReachable(at(-9000.0, 0.0)));  // the other way, unobstructed
    }

    // Steps of two cells must not jump over the cell between
    void thinRidgeIsNotJumped()
    {
        const auto range = glideRange(altitude, terrain([](double east, double north) { return isThinRidge(east, north) ? 5000.0 : 0.0; }));
        QVERIFY(range.isReachable(at(2500.0, 0.0)));
        QVERIFY(!range.isReachable(at(4000.0, 0.0)));
        QVERIFY(!range.isReachable(at(4000.0, 5000.0)));
    }

    void unknownTerrainIsAnObstacle()
    {
        const auto range = glideRange(altitude, terrain([](double east, double) {
            return east > 1000.0 ? std::numeric_limits<double>::quiet_NaN() : 0.0;
        }));
        QVERIFY(!range.isReachable(at(5000.0, 0.0)));
        QVERIFY(range.isReachable(at(-5000.0, 0.0)));
    }

    // Moving by a little more than a cell looks up only the cells new to the
    // window. Every cell, reused or not, holds the elevation at its centre:
    // on sloped terrain, a value in the wrong cell would show.
    void terrainIsReused()
    {
        const auto slope = terrain([](double east, double north) { return (0.01 * east) + (0.02 * north); });
        TerrainGrid grid(slope);
        const GlideRange first(center, altitude, glideRatio, margin, cellSize, grid);
        const auto side = static_cast<size_t>(grid.frame().side);
        QCOMPARE(grid.lookups(), side * side);

        const GlideRange second(at(300.0, 0.0), altitude, glideRatio, margin, cellSize, grid);
        QVERIFY(grid.lookups() > 0);
        QVERIFY(grid.lookups() <= 2 * side);
        for (int y = 0; y < grid.frame().side; ++y)
        {
            for (int x = 0; x < grid.frame().side; ++x)
            {
                QVERIFY(std::abs(grid.elevation(x, y) - slope(grid.frame().coordinate(x, y))) < 0.01);
            }
        }
    }

    // A small climb widens the window by a cell at most: the cells keep their size
    void terrainIsReusedWhileClimbing()
    {
        TerrainGrid grid(flat());
        const GlideRange first(center, altitude, glideRatio, margin, cellSize, grid);
        const GlideRange second(center, altitude + 10.0, glideRatio, margin, cellSize, grid);
        const auto side = static_cast<size_t>(grid.frame().side);
        QVERIFY(grid.lookups() <= 4 * side);
    }

    // The grid is global: however far the aircraft flies, each move looks up
    // only the cells new to the window
    void terrainIsReusedOnLongFlights()
    {
        TerrainGrid grid(flat());
        const GlideRange first(center, altitude, glideRatio, margin, cellSize, grid);
        const auto side = static_cast<size_t>(grid.frame().side);
        for (double east = 300.0; east <= 50000.0; east += 300.0)
        {
            const GlideRange next(at(east, 0.0), altitude, glideRatio, margin, cellSize, grid);
            QVERIFY2(grid.lookups() <= 2 * side, qPrintable(u"%1 m east"_s.arg(east)));
        }
    }

    // Far north, cells of the same longitude step are much narrower east–west
    void terrainStartsOverFarNorth()
    {
        TerrainGrid grid(flat());
        const GlideRange first(center, altitude, glideRatio, margin, cellSize, grid);
        const GlideRange second(at(0.0, 600000.0), altitude, glideRatio, margin, cellSize, grid);
        const auto side = static_cast<size_t>(grid.frame().side);
        QCOMPARE(grid.lookups(), side * side);
        QVERIFY(std::abs((grid.frame().eastSize(grid.frame().side / 2) / cellSize) - 1.0) < 0.01);
    }

    void nothingReachableBelowMargin()
    {
        const auto range = glideRange(100.0, flat());
        QVERIFY(!range.isReachable(center));
        QVERIFY(!Navigation::toGeoJSON(range).contains("MultiPolygon"));
        QVERIFY(!Navigation::toGeoJSON(range).contains("MultiLineString"));
    }
};


QTEST_GUILESS_MAIN(tst_GlideRange)
#include "tst_GlideRange.moc"
