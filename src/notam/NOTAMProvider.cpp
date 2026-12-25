/***************************************************************************
 *   Copyright (C) 2023-2024 by Stefan Kebekus                             *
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

#include <QFile>
#include <QDebug>
#include <QJsonArray>
#include <QTimer>
#include <chrono>

#include "config.h"
#include "fileFormats/DataFileAbstract.h"
#include "navigation/Navigator.h"
#include "notam/NOTAMProvider.h"
#include "positioning/PositionProvider.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;

namespace {

// First entry of the file notam.dat. In files that start with anything else, the
// NOTAM lists are ignored. The read markings, which come next in the file, are
// always read; their format must therefore not change. The commit alone is not enough: it is empty in builds outside of a
// git repository, and does not change with uncommitted edits. Increase the
// number whenever the format of the NOTAM lists changes.
const auto cacheMagicString = QStringLiteral(GIT_COMMIT "/2");

} // namespace


//
// Constructor/Destructor
//

NOTAM::NOTAMProvider::NOTAMProvider(QObject* parent) :
    GlobalObject(parent)
{
}

void NOTAM::NOTAMProvider::deferredInitialization()
{
    // Load NOTAM data from file in stdFileName, then clean the data (which potentially triggers save()).
    QList<NOTAMList> newNotamLists;
    auto inputFile = QFile(m_stdFileName);
    if (inputFile.open(QIODevice::ReadOnly))
    {
        QDataStream inputStream(&inputFile);
        QString magicString;
        inputStream >> magicString;

        // The read markings are user data and must survive app updates. Read
        // them no matter which version of the app wrote the file.
        inputStream >> m_readNotams;
        if (inputStream.status() != QDataStream::Ok)
        {
            qWarning() << "NOTAMProvider: discarding damaged cache file" << m_stdFileName;
            m_readNotams.clear();
        }
        else if (magicString == cacheMagicString)
        {
            inputStream >> newNotamLists;
            if (inputStream.status() != QDataStream::Ok)
            {
                // Truncated or damaged cache: start empty rather than with
                // partially read data.
                qWarning() << "NOTAMProvider: discarding damaged NOTAM lists in cache file" << m_stdFileName;
                newNotamLists.clear();
            }
        }

        // Versions up to 3.5.18 stored bare NOTAM numbers, which do not identify
        // a NOTAM. Identifiers contain a space, see NOTAM::identifier.
        m_readNotams.removeIf([](const QString& identifier) { return !identifier.contains(u' '); });
    }
    m_notamLists = cleaned(newNotamLists);

    // Wire up updateData. Check NOTAM database after start, and whenever the flight route changes.
    QTimer::singleShot(0, this, &NOTAMProvider::updateData);
    connect(navigator()->flightRoute(), &Navigation::FlightRoute::waypointsChanged, this, &NOTAMProvider::updateData);
    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::approximateLastValidCoordinateChanged, this, &NOTAMProvider::updateData);

    // Clean and check the NOTAM database the data every hour.
    auto* timer = new QTimer(this);
    timer->start(59min);
    connect(timer, &QTimer::timeout, this, [this]() {
        updateData();
        m_notamLists = cleaned(m_notamLists);
    });


    // Setup Bindings
    m_controlPoints4FlightRoute.setBinding([this]() {return computeControlPoints4FlightRoute();});
    m_geoJSON.setBinding([this]() {return computeGeoJSON();});
    m_lastUpdate.setBinding([this]() {return computeLastUpdate();});
    m_status.setBinding([this]() {return computeStatus();});

    // Setup Notifiers
    // -- Save the NOTAM data every time that the database changes
    m_saveNotifier = m_notamLists.addNotifier([this]() {save();});
}

NOTAM::NOTAMProvider::~NOTAMProvider()
{
    // Break all bindings before destruction proceeds
    m_controlPoints4FlightRoute.takeBinding();
    m_geoJSON.takeBinding();
    m_lastUpdate.takeBinding();
    m_status.takeBinding();

    for(const auto& networkReply : m_networkReplies)
    {
        if (networkReply.isNull())
        {
            continue;
        }
        disconnect(networkReply, nullptr, this, nullptr);
        networkReply->abort();
        delete networkReply;
    }
    m_networkReplies.clear();
}


//
// Methods
//

NOTAM::NOTAMList NOTAM::NOTAMProvider::notams(const GeoMaps::Waypoint& waypoint)
{
    // Paranoid safety checks
    if (!waypoint.coordinate().isValid())
    {
        return {};
    }

    // Check if notams for the location are present in our database.
    // Go through the database, oldest to newest.
    for(const auto& notamList : m_notamLists.value())
    {
        // Disregard outdated notamLists
        if (notamList.isOutdated())
        {
            continue;
        }

        if (notamList.region().contains(waypoint.coordinate()))
        {
            // If motamList needs an update, then ask for an update
            if (notamList.needsUpdate())
            {
                startRequest(waypoint.coordinate());
            }
            return notamList.restricted(waypoint);
        }
    }

    // Check if internet requests NOTAMs for the location are pending.
    // In that case, return an empty list.
    for(const auto& networkReply : m_networkReplies)
    {
        // Paranoid safety checks
        if (networkReply.isNull())
        {
            continue;
        }
        if (!networkReply->isRunning())
        {
            continue;
        }
        auto area = networkReply->property("area").value<QGeoCircle>();
        if (!area.isValid())
        {
            continue;
        }
        if (area.contains(waypoint.coordinate()))
        {
            return {};
        }
    }

    // We have no data for the waypoint and no pending internet requests. So,
    // start a new internet request and return an empty list.
    startRequest(waypoint.coordinate());
    return {};
}

void NOTAM::NOTAMProvider::setRead(const QString& identifier, bool read)
{
    if (read)
    {
        m_readNotams.prepend(identifier);
        if (m_readNotams.size() > maxReadNotams)
        {
            m_readNotams.resize(maxReadNotams);
        }
    }
    else
    {
        m_readNotams.removeAll(identifier);
    }
    save();
}


//
// Private Methods
//

QList<NOTAM::NOTAMList> NOTAM::NOTAMProvider::cleaned(const QList<NOTAMList>& notamLists, const QSet<QString>& cancelledNotams)
{
    QList<NOTAMList> newNotamLists;
    QSet<QGeoCircle> regionsSeen;

    // Iterate over notamLists, newest lists first
    for(const auto& notamList : notamLists)
    {
        // If this notamList is outdated, then so all all further ones. We can thus end here.
        if (notamList.isOutdated())
        {
            break;
        }

        // If a newer notamList has the same region, then the data in this list
        // is irrelevant. Skip over this list.
        if (regionsSeen.contains(notamList.region()))
        {
            continue;
        }

        regionsSeen += notamList.region();

        auto cleanedList = notamList.cleaned(cancelledNotams);
        newNotamLists.append(cleanedList);
    }

    return newNotamLists;
}

void NOTAM::NOTAMProvider::downloadFinished()
{
    auto newNotamList = m_notamLists.value();
    QSet<QString> cancelledNotams;

    m_networkReplies.removeAll(nullptr);
    for(const auto& networkReply : m_networkReplies)
    {
        // Paranoid safety checks
        if (networkReply.isNull())
        {
            continue;
        }
        if (networkReply->isRunning())
        {
            continue;
        }
        if (!networkReply->isFinished())
        {
            continue;
        }
        if (networkReply->error() != QNetworkReply::NoError)
        {
            // Network error? Then try again in 5 minutes.
            QTimer::singleShot(5min, this, &NOTAMProvider::updateData);
            networkReply->deleteLater();
            continue;
        }

        auto region = networkReply->property("area").value<QGeoCircle>();
        auto data = networkReply->readAll();
        networkReply->deleteLater();

        // Accept only a well-formed NOTAM response. Anything else (an error
        // object, HTML from an intermediary) is treated like a network error,
        // so that it is not cached as "no NOTAMs in this area".
        auto jsonDoc = QJsonDocument::fromJson(data);
        if (!jsonDoc.isObject() || !jsonDoc.object().value(u"items"_s).isArray())
        {
            qWarning() << "NOTAMProvider: unexpected response, retrying in 5 minutes";
            QTimer::singleShot(5min, this, &NOTAMProvider::updateData);
            continue;
        }
        NOTAMList const notamList(jsonDoc, region, &cancelledNotams);
        newNotamList.prepend(notamList);
    }
    m_notamLists = cleaned(newNotamList, cancelledNotams);
}

bool NOTAM::NOTAMProvider::hasDataForPosition(const QGeoCoordinate& position, bool includeDataThatNeedsUpdate, bool includeRunningDownloads) const
{
    if (!position.isValid())
    {
        return true;
    }

    for(const auto& notamList : m_notamLists.value())
    {
        if (notamList.isOutdated())
        {
            continue;
        }
        if (notamList.needsUpdate() && !includeDataThatNeedsUpdate)
        {
            continue;
        }

        const auto region = notamList.region();
        if (!region.isValid())
        {
            continue;
        }
        if (region.radius() - region.center().distanceTo(position) >= minimumRadiusPoint.toM())
        {
            return true;
        }
    }

    if (includeRunningDownloads)
    {
        for(const auto& networkReply : m_networkReplies)
        {
            // Paranoid safety checks
            if (networkReply.isNull())
            {
                continue;
            }
            if (!networkReply->isRunning())
            {
                continue;
            }
            auto region = networkReply->property("area").value<QGeoCircle>();
            if (region.radius() - region.center().distanceTo(position) >= minimumRadiusPoint.toM())
            {
                return true;
            }
        }
    }

    return false;
}

void NOTAM::NOTAMProvider::save() const
{
    // Serialise first, then write atomically, so that an interrupted write
    // cannot leave a truncated cache behind.
    QByteArray data;
    {
        QDataStream outputStream(&data, QIODeviceBase::WriteOnly);
        outputStream << cacheMagicString;
        outputStream << m_readNotams;
        outputStream << m_notamLists.value();
        if (outputStream.status() != QDataStream::Ok)
        {
            qWarning() << "NOTAMProvider::save: serialization failed for" << m_stdFileName;
            return;
        }
    }
    (void)FileFormats::DataFileAbstract::saveFileAtomically(m_stdFileName, data);
}

void NOTAM::NOTAMProvider::startRequest(const QGeoCoordinate& coordinate)
{
    if (!coordinate.isValid())
    {
        return;
    }

    // If data exists for marginRadius around that coordinate or if that data is already
    // requested for download, then return immediately.
    if (hasDataForPosition(coordinate, false, true))
    {
        return;
    }

    const QGeoCoordinate coordinateRounded( qRound(coordinate.latitude()), qRound(coordinate.longitude()) );
    // The proxy merges all FAA result pages into one response and ignores any
    // paging parameters, so none are sent.
    auto urlString = u"https://enroute-data.akaflieg-freiburg.de/enrouteProxy/notam.php?"
                     "locationLongitude=%1&"
                     "locationLatitude=%2&"
                     "locationRadius=%3"_s
                         .arg(coordinateRounded.longitude())
                         .arg(coordinateRounded.latitude())
                         .arg( qRound(requestRadius.toNM()) );
    QNetworkRequest const request(urlString);

    auto* reply = GlobalObject::networkAccessManager()->get(request);
    reply->setProperty("area", QVariant::fromValue(QGeoCircle(coordinateRounded, requestRadius.toM())) );

    connect(reply, &QNetworkReply::finished, this, &NOTAMProvider::downloadFinished);
    connect(reply, &QNetworkReply::errorOccurred, this, &NOTAMProvider::downloadFinished);

    m_networkReplies.append(reply);
}

void NOTAM::NOTAMProvider::updateData()
{
    startRequest(GlobalObject::positionProvider()->approximateLastValidCoordinate());
    for(const auto& pos : m_controlPoints4FlightRoute.value())
    {
        startRequest(pos);
    }
}


//
// Private Members and Member Computing Methods
//

QList<QGeoCoordinate> NOTAM::NOTAMProvider::computeControlPoints4FlightRoute()
{
    auto* route = navigator()->flightRoute();
    if (route == nullptr)
    {
        return {};
    }

    auto minDistControlPoints = (minimumRadiusPoint-minimumRadiusFlightRoute)*2.0;

    QList<QGeoCoordinate> result;
    result += route->geoPath();
    for (const auto& leg : route->legs())
    {
        if (leg.distance() > maximumFlightRouteLegLength)
        {
            continue;
        }

        auto startCoordinate = leg.startPoint().coordinate();
        auto endCoordinate = leg.endPoint().coordinate();
        while (startCoordinate.distanceTo(endCoordinate) > minDistControlPoints.toM())
        {
            auto azimuth = startCoordinate.azimuthTo(endCoordinate);
            startCoordinate = startCoordinate.atDistanceAndAzimuth(minDistControlPoints.toM(), azimuth);
            result += startCoordinate;
        }
    }

    return result;
}

// Computes a GeoJSON FeatureCollection for all current NOTAMs.
//
// NOTAMs in the same ~1 km grid cell that have different categories
// will all be shown with the generic NOTAM icon.
//
// Two NOTAMs that are close together but not at identical coordinates
// each produce a map feature with the same resolved category icon.
// At typical zoom levels they overlap visually and look like one icon;
// at high zoom you might see two identical icons right next to each other.
QByteArray NOTAM::NOTAMProvider::computeGeoJSON() const
{
    // Helper: round coordinate to ~0.01° grid (~1 km) so that nearby
    // NOTAMs (e.g. multiple NOTAMs for the same airport) are grouped
    // together when deciding which icon to show.
    auto roundedKey = [](const QGeoCoordinate& c) -> QPair<int,int> {
        return { qRound(c.latitude() * 100), qRound(c.longitude() * 100) };
    };

    // First pass: collect the category per rounded location.
    // If all NOTAMs in a cell share the same category, keep it.
    // Otherwise fall back to the generic NOTAM icon.
    QHash<QPair<int,int>, QString> cellCategory;
    for(const auto& notamList : m_notamLists.value())
    {
        for(const auto& notam : notamList.notams())
        {
            auto coordinate = notam.coordinate();
            if (!coordinate.isValid())
            {
                continue;
            }
            auto key = roundedKey(coordinate);
            auto cat = notam.category();
            if (!cellCategory.contains(key))
            {
                cellCategory[key] = cat;
            }
            else if (cellCategory.value(key) != cat)
            {
                cellCategory[key] = u"NOTAM"_s;
            }
        }
    }

    // Second pass: build GeoJSON features, one per coordinate.
    QList<QJsonObject> result;
    QSet<QGeoCoordinate> coordinatesSeen;

    for(const auto& notamList : m_notamLists.value())
    {
        for(const auto& notam : notamList.notams())
        {
            auto coordinate = notam.coordinate();
            if (!coordinate.isValid())
            {
                continue;
            }

            // If we already have a waypoint for that coordinate, then don't add another one.
            if (coordinatesSeen.contains(coordinate))
            {
                continue;
            }
            coordinatesSeen += coordinate;

            auto feature = notam.GeoJSON();
            auto resolvedCat = cellCategory.value(roundedKey(coordinate));
            if (resolvedCat != notam.category())
            {
                // Mixed categories at this location: use resolved (generic) icon
                auto properties = feature[u"properties"_s].toObject();
                properties[u"CAT"_s] = resolvedCat;
                feature[u"properties"_s] = properties;
            }
            result.append(feature);
        }
    }

    QJsonArray waypointArray;
    for(const auto& jsonObject : result)
    {
        waypointArray.append(jsonObject);
    }
    QJsonObject jsonObj;
    jsonObj.insert(QStringLiteral("type"), "FeatureCollection");
    jsonObj.insert(QStringLiteral("features"), waypointArray);

    QJsonDocument doc;
    doc.setObject(jsonObj);
    return doc.toJson();
}

QDateTime NOTAM::NOTAMProvider::computeLastUpdate() const
{
    auto notamLists = m_notamLists.value();
    if (notamLists.isEmpty())
    {
        return {};
    }
    return notamLists[0].retrieved();
}

QString NOTAM::NOTAMProvider::computeStatus() const
{
    if (!hasDataForPosition(GlobalObject::positionProvider()->approximateLastValidCoordinate(), true, false))
    {
        return tr("NOTAMs not current around own position, requesting update");
    }

    for(const auto& pos : m_controlPoints4FlightRoute.value())
    {
        if (!hasDataForPosition(pos, true, false))
        {
            return tr("NOTAMs not current around waypoint, requesting update");
        }
    }
    return {};
}






//
// Private Methods
//

