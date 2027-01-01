/***************************************************************************
 *   Copyright (C) 2019-2025 by Stefan Kebekus                             *
 *   stefan.kebekus@gmail.com                                              *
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

#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QHash>
#include <QSettings>

#ifdef Q_OS_IOS
#include "ios/ObjCAdapter.h"
#endif

#include "GlobalObject.h"
#include "GlobalSettings.h"
#include "Sensors.h"
#include "Units.h"
#include "navigation/Navigator.h"
#include "positioning/PositionProvider.h"
#include "traffic/TrafficDataProvider.h"


using namespace Qt::Literals::StringLiterals;

namespace {

// Night-mode ownship icons are recolored versions of the day icons. To run
// the SVG transformation only once per icon, use a lazy cache keyed by the
// icon base name.
using StringStringHash = QHash<QString, QString>;
Q_GLOBAL_STATIC(StringStringHash, nightIconCache)

} // namespace


Positioning::PositionProvider::~PositionProvider()
{
    // Break all bindings before destruction proceeds
    m_icon.takeBinding();
    m_pressureAltitude.takeBinding();
    m_statusString.takeBinding();
    m_incomingPositionInfo.takeBinding();
}


#ifdef Q_OS_IOS
namespace {
// Setting: the user has answered the dialog of iOS that offers to change
// location access from "While Using the App" to "Always"
const auto backgroundPermissionAnsweredKey = u"PositionProvider/backgroundPermissionAnswered"_s;
} // namespace
#endif


Positioning::PositionProvider::PositionProvider(QObject* parent)
    : QObject(parent),
    m_receivingPositionInfo(false)
{
    // Restore the last valid coordiante and track
    QSettings const settings;
    QGeoCoordinate tmp;
    tmp.setLatitude(settings.value(QStringLiteral("PositionProvider/lastValidLatitude"), m_lastValidCoordinate.value().latitude()).toDouble());
    tmp.setLongitude(settings.value(QStringLiteral("PositionProvider/lastValidLongitude"), m_lastValidCoordinate.value().longitude()).toDouble());
    tmp.setAltitude(settings.value(QStringLiteral("PositionProvider/lastValidAltitude"), m_lastValidCoordinate.value().altitude()).toDouble());
    if ((tmp.type() == QGeoCoordinate::Coordinate2D) || (tmp.type() == QGeoCoordinate::Coordinate3D)) {
        m_lastValidCoordinate = tmp;
    }
    m_lastValidTT = Units::Angle::fromDEG( qBound(0, settings.value(QStringLiteral("PositionProvider/lastValidTrack"), 0).toInt(), 359) );
    m_approximateLastValidCoordinate = m_lastValidCoordinate.value();

    // Start deferred initialization
    QTimer::singleShot(0, this, &Positioning::PositionProvider::deferredInitialization);

    // Save position at regular intervals
    auto* saveTimer = new QTimer(this);
    saveTimer->setInterval(1min + 57s);
    saveTimer->setSingleShot(false);
    connect(saveTimer, &QTimer::timeout, this, &Positioning::PositionProvider::savePositionAndTrack);
    connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, &Positioning::PositionProvider::savePositionAndTrack);
    saveTimer->start();
}

void Positioning::PositionProvider::deferredInitialization()
{
    // Setup bindings that refer to other global objects
    m_icon.setBinding([this]() {
        // Icon shape, depending on the quality of the position info
        auto info = m_positionInfo.value();
        auto base = u"withDirection"_s;
        if (!info.isValid())
        {
            base = u"noPosition"_s;
        }
        else if (!info.trueTrack().isFinite())
        {
            base = u"noDirection"_s;
        }

        if (!GlobalObject::globalSettings()->nightMode())
        {
            return u"/icons/self-"_s + base + u".svg"_s;
        }

        const auto cachedIcon = nightIconCache->constFind(base);
        if (cachedIcon != nightIconCache->constEnd())
        {
            return *cachedIcon;
        }

        QFile svgFile(u":/icons/self-"_s + base + u".svg"_s);
        if (!svgFile.open(QIODevice::ReadOnly))
        {
            return QString();
        }
        QString svgContent = QString::fromUtf8(svgFile.readAll());
        // Mute the saturated blue (same night hue as in the map sprite
        // sheet), flip the white halo to dark, dim the gray.
        svgContent.replace(u"#1000b0"_s, u"#5d53b9"_s);
        svgContent.replace(u"#ffffff"_s, u"#303030"_s);
        svgContent.replace(u"#b0b0b0"_s, u"#909090"_s);
        auto newIcon = u"data:image/svg+xml;base64,"_s + QString::fromLatin1(svgContent.toUtf8().toBase64());
        nightIconCache->insert(base, newIcon);
        return newIcon;
    });
    m_pressureAltitude.setBinding([this]() {return computePressureAltitude();});
    m_statusString.setBinding([this]() {return computeStatusString();});
    m_incomingPositionInfo.setBinding([this]() {return computeIncomingPositionInfo();});
    m_incomingPositionInfoNotifier = m_incomingPositionInfo.addNotifier([this]() {onIncomingPositionInfoUpdated();});

    // Watch pressure altitude and position info for implausible differences
    // between pressure altitude and geometric altitude.
    m_pressureAltitudeNotifier = m_pressureAltitude.addNotifier([this]() {updatePressureAltitudeImplausible();});
    connect(this, &Positioning::PositionProvider::positionInfoChanged,
            this, &Positioning::PositionProvider::updatePressureAltitudeImplausible);

    connect(qGuiApp, &QGuiApplication::applicationStateChanged,
            this, &Positioning::PositionProvider::updateSatelliteUpdates);

#ifdef Q_OS_IOS
    m_backgroundPermissionTimer.setSingleShot(true);
    connect(&m_backgroundPermissionTimer, &QTimer::timeout, this, [this]() {
        m_backgroundPermissionRequested = false;
        updateBackgroundLocation(false);
    });
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (m_backgroundPermissionRequested && (state == Qt::ApplicationActive)) {
            // The user has closed the dialog. Give iOS a moment to update the
            // authorization status.
            QSettings().setValue(backgroundPermissionAnsweredKey, true);
            m_backgroundPermissionTimer.start(500ms);
        }
    });
#endif

    onIncomingPositionInfoUpdated();
}

void Positioning::PositionProvider::onIncomingPositionInfoUpdated()
{
    auto newInfo = m_incomingPositionInfo.value();
    if (!newInfo.isValid())
    {
        m_receivingPositionInfo = false;
        m_positionInfo = newInfo;
        return;
    }

    // If no vertical speed has been provided by the system, we compute our own.
    auto oldInfo = positionInfo();
    auto oldTimeStamp = oldInfo.timestamp();
    auto newTimeStamp = newInfo.timestamp();
    if (!newInfo.verticalSpeed().isFinite()
        && newInfo.trueAltitudeAMSL().isFinite()
        && oldInfo.trueAltitudeAMSL().isFinite()
        && (newTimeStamp != oldTimeStamp))
    {
        auto deltaV = (newInfo.trueAltitudeAMSL() - oldInfo.trueAltitudeAMSL());
        auto deltaT = Units::Timespan::fromMS( static_cast<double>(oldTimeStamp.msecsTo(newTimeStamp)) );
        auto vSpeed = deltaV/deltaT;
        if (vSpeed.isFinite())
        {
            if (oldInfo.verticalSpeed().isFinite())
            {
                vSpeed = 0.8*vSpeed + 0.2*oldInfo.verticalSpeed();
            }
            QGeoPositionInfo tmp = newInfo;
            QString const src = newInfo.source();
            tmp.setAttribute(QGeoPositionInfo::VerticalSpeed, vSpeed.toMPS());
            newInfo = PositionInfo(tmp, src);
        }
    }

    // Set new info
    m_positionInfo = newInfo;
    m_receivingPositionInfo = true;

    m_lastValidCoordinate = newInfo.coordinate();
    auto TT = newInfo.trueTrack();
    if (TT.isFinite())
    {
        m_lastValidTT = TT;
    }
    if (!m_approximateLastValidCoordinate.value().isValid())
    {
        m_approximateLastValidCoordinate = m_lastValidCoordinate.value();
    }
    if (m_approximateLastValidCoordinate.value().isValid()
        && (m_approximateLastValidCoordinate.value().distanceTo(m_lastValidCoordinate) > 10000))
    {
        m_approximateLastValidCoordinate = m_lastValidCoordinate.value();
    }
}

void Positioning::PositionProvider::savePositionAndTrack()
{
    // Save the last valid coordinate
    QSettings settings;
    settings.setValue(QStringLiteral("PositionProvider/lastValidLatitude"), m_lastValidCoordinate.value().latitude());
    settings.setValue(QStringLiteral("PositionProvider/lastValidLongitude"), m_lastValidCoordinate.value().longitude());
    settings.setValue(QStringLiteral("PositionProvider/lastValidAltitude"), m_lastValidCoordinate.value().altitude());

    // Save the last valid track
    settings.setValue(QStringLiteral("PositionProvider/lastValidTrack"), m_lastValidTT.value().toDEG());
}

QGeoCoordinate Positioning::PositionProvider::lastValidCoordinate()
{
    auto *positionProvider = GlobalObject::positionProvider();
    if (positionProvider == nullptr) {
        return {};
    }
    return positionProvider->m_lastValidCoordinate.value();
}

Units::Angle Positioning::PositionProvider::lastValidTT()
{
    auto *positionProvider = GlobalObject::positionProvider();
    if (positionProvider == nullptr) {
        return {};
    }
    return positionProvider->m_lastValidTT.value();
}


//
// Computing Functions/Bindings
//

QString Positioning::PositionProvider::computeStatusString()
{
    if (m_positionInfo.value().isValid())
    {
        QString result = QStringLiteral("<ul style='margin-left:-25px;'>");
        result += QStringLiteral("<li>%1: %2</li>").arg(tr("Source"), m_positionInfo.value().source());
        result += QStringLiteral("<li>%1</li>").arg(tr("Receiving position information"));
        result += u"</ul>"_s;
        return result;
    }

    QString result = QStringLiteral("<p>%1</p><ul style='margin-left:-25px;'>").arg(tr("Not receiving position information"));
    result += QStringLiteral("<li>%1: %2</li>").arg( satelliteSource.sourceName(), satelliteSource.statusString());
    result += QStringLiteral("<li>%1: %2</li>").arg( tr("Traffic receiver"), tr("Not receiving position information"));
    result += u"</ul>"_s;
    return result;
}

Positioning::PositionInfo Positioning::PositionProvider::computeIncomingPositionInfo()
{
    // This method is called if one of our providers has a new position info.
    // We go through the list of providers in order of preference, to find the first one
    // that has a valid position info available for us.
    PositionInfo newInfo;

    if (GlobalObject::globalSettings()->positioningByTrafficDataReceiver())
    {
        // Priority #1: Traffic data provider
        auto* trafficDataProvider = GlobalObject::trafficDataProvider();
        if (trafficDataProvider != nullptr)
        {
            newInfo = trafficDataProvider->positionInfo();
        }

        // Priority #2: Built-in sat receiver
        if (!newInfo.isValid())
        {
            newInfo = satelliteSource.positionInfo();
        }
    }
    else
    {
        // Priority #1: Built-in sat receiver
        newInfo = satelliteSource.positionInfo();

        // Priority #2: Traffic data provider
        if (!newInfo.isValid())
        {
            auto* trafficDataProvider = GlobalObject::trafficDataProvider();
            if (trafficDataProvider != nullptr)
            {
                newInfo = trafficDataProvider->positionInfo();
            }
        }
    }
    return newInfo;
}

Units::Distance Positioning::PositionProvider::computePressureAltitude()
{
    auto pAlt = GlobalObject::trafficDataProvider()->pressureAltitude();
    if (pAlt.isFinite() || !GlobalObject::navigator()->aircraft().cabinPressureEqualsStaticPressure())
    {
        return pAlt;
    }

    return GlobalObject::sensors()->pressureAltitude();
}

void Positioning::PositionProvider::updatePressureAltitudeImplausible()
{
    auto pressureAltitude = m_pressureAltitude.value();
    auto geometricAltitude = m_positionInfo.value().trueAltitudeAMSL();

    // If one of the two altitudes is unavailable, then plausibility cannot be
    // judged. Err on the side of not warning.
    if (!pressureAltitude.isFinite() || !geometricAltitude.isFinite())
    {
        m_pressureAltitudeDivergenceTimer.invalidate();
        m_pressureAltitudeImplausible = false;
        return;
    }

    auto divergence = qAbs(pressureAltitude - geometricAltitude);
    if (divergence < pressureAltitudePlausibleThreshold)
    {
        m_pressureAltitudeDivergenceTimer.invalidate();
        m_pressureAltitudeImplausible = false;
        return;
    }
    if (divergence > pressureAltitudeImplausibleThreshold)
    {
        if (!m_pressureAltitudeDivergenceTimer.isValid())
        {
            m_pressureAltitudeDivergenceTimer.start();
        }
        if (m_pressureAltitudeDivergenceTimer.hasExpired(pressureAltitudeImplausibleDwellTime_ms))
        {
            m_pressureAltitudeImplausible = true;
        }
    }
    // Divergence between the two thresholds: keep the current state.
}


void Positioning::PositionProvider::startUpdates()
{
    m_updatesRequested = true;
    updateSatelliteUpdates();
}


void Positioning::PositionProvider::setBackgroundUpdates(const QString& caller, bool enable, bool mayAsk)
{
    if (enable) {
        m_backgroundUpdateCallers.insert(caller);
    } else {
        m_backgroundUpdateCallers.remove(caller);
    }
    updateBackgroundLocation(mayAsk);
    updateSatelliteUpdates();
}


void Positioning::PositionProvider::updateBackgroundLocation([[maybe_unused]] bool mayAsk)
{
#ifdef Q_OS_IOS
    if (m_backgroundUpdateCallers.isEmpty()) {
        m_backgroundPermissionRequested = false;
        m_backgroundPermissionTimer.stop();
        ObjCAdapter::disableBackgroundLocation();
        return;
    }

    // The user is being asked already; the timer takes care of the rest
    if (m_backgroundPermissionRequested) {
        return;
    }

    switch (ObjCAdapter::enableBackgroundLocation(mayAsk, QSettings().value(backgroundPermissionAnsweredKey, false).toBool())) {
    case ObjCAdapter::BackgroundLocation::Active:
        emit backgroundLocationAvailable();
        break;
    case ObjCAdapter::BackgroundLocation::Requested:
        // iOS shows no dialog if the user has allowed location access only
        // once. In that case, nothing happens until the timer fires.
        m_backgroundPermissionRequested = true;
        m_backgroundPermissionTimer.start(30s);
        break;
    case ObjCAdapter::BackgroundLocation::Unavailable:
        emit backgroundLocationUnavailable();
        break;
    }
#endif
}


void Positioning::PositionProvider::updateSatelliteUpdates()
{
    if (!m_updatesRequested) {
        return;
    }
    // Inactive (Control Center, incoming call) keeps positioning running
    if ((QGuiApplication::applicationState() == Qt::ApplicationSuspended) && m_backgroundUpdateCallers.isEmpty()) {
        satelliteSource.stopUpdates();
    } else {
        satelliteSource.startUpdates();
    }
}
