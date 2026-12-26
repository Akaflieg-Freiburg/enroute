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

#include <QElapsedTimer>
#include <QGeoCoordinate>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>

#include "navigation/TerrainGrid.h"

/*! \brief Glide range as GeoJSON for the map (proof of concept)
 *
 *  Computes Navigation::GlideRange over the installed terrain maps whenever
 *  position or altitude change, but at most once per second.
 */
class GlideRangeOverlay : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QGeoCoordinate position MEMBER m_position WRITE setPosition)
    Q_PROPERTY(double altitudeAMSL MEMBER m_altitudeAMSL WRITE setAltitudeAMSL)
    Q_PROPERTY(QByteArray geoJSON READ geoJSON NOTIFY geoJSONChanged)

public:
    explicit GlideRangeOverlay(QObject* parent = nullptr);

    void setPosition(const QGeoCoordinate& position);
    void setAltitudeAMSL(double altitudeAMSL);
    [[nodiscard]] QByteArray geoJSON() const { return m_geoJSON; }

signals:
    void geoJSONChanged();

private:
    void scheduleComputation();
    void compute();

    QGeoCoordinate m_position;
    double m_altitudeAMSL {qQNaN()};
    // MapLibre rejects an empty document before the first computation
    QByteArray m_geoJSON {R"({"type":"FeatureCollection","features":[]})"};
    QTimer m_throttle;
    QElapsedTimer m_sinceComputation;
    // Kept between computations, which then look up only cells new to it
    Navigation::TerrainGrid m_terrain;
};
