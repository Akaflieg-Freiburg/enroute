/***************************************************************************
 *   Copyright (C) 2022-2026 by Stefan Kebekus                             *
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

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QXmlStreamWriter>
#include <algorithm>
#include <iterator>

#include "fileFormats/CUP.h"
#include "fileFormats/DataFileAbstract.h"
#include "fileFormats/FPL.h"
#include "fileFormats/PLN.h"
#include "geomaps/GPX.h"
#include "geomaps/GeoJSON.h"
#include "geomaps/WaypointLibrary.h"

using namespace Qt::Literals::StringLiterals;


GeoMaps::WaypointLibrary::WaypointLibrary(QObject *parent)
    : QAbstractListModel(parent)
{
    // Load first and connect afterwards, so that the initial load does not
    // write the file back. If the file is damaged and could not be backed up,
    // then never write it, because that would destroy the user's data.
    if (loadStandardFile())
    {
        connect(this, &GeoMaps::WaypointLibrary::waypointsChanged, this, [this]() { (void)save(); });
    }
}


//
// Getter Methods
//

QByteArray GeoMaps::WaypointLibrary::toGeoJSON(const QStringList& entryIds) const
{
    QJsonArray waypointArray;
    foreach (const auto& waypoint, waypointsFor(entryIds))
    {
        if (waypoint.isValid())
        {
            waypointArray.append(waypoint.toJSON());
        }
    }

    QJsonObject jsonObj;
    jsonObj.insert(QStringLiteral("type"), "FeatureCollection");
    jsonObj.insert(QStringLiteral("enroute"), GeoMaps::GeoJSON::indicatorWaypointLibrary());
    jsonObj.insert(QStringLiteral("features"), waypointArray);

    QJsonDocument doc;
    doc.setObject(jsonObj);
    return doc.toJson();
}


//
// Model API
//

int GeoMaps::WaypointLibrary::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
    {
        return 0;
    }
    return static_cast<int>(m_waypoints.size());
}


QVariant GeoMaps::WaypointLibrary::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || (index.row() < 0) || (index.row() >= m_waypoints.size()))
    {
        return {};
    }

    auto const& waypoint = m_waypoints.at(index.row());
    switch (role)
    {
    case WaypointRole:
        return QVariant::fromValue(waypoint);
    case NameRole:
    case Qt::DisplayRole:
        return waypoint.name();
    case EntryIdRole:
        return m_entryIds.at(index.row());
    default:
        return {};
    }
}


QHash<int, QByteArray> GeoMaps::WaypointLibrary::roleNames() const
{
    return {{WaypointRole, "waypoint"}, {NameRole, "name"}, {EntryIdRole, "entryId"}};
}


//
// Methods
//

void GeoMaps::WaypointLibrary::add(const GeoMaps::Waypoint &waypoint)
{
    if (!waypoint.isValid())
    {
        return;
    }

    auto const row = insertionRow(waypoint.name());
    beginInsertRows({}, row, row);
    m_waypoints.insert(row, waypoint);
    m_entryIds.insert(row, newEntryId());
    endInsertRows();
    emit waypointsChanged();
}


void GeoMaps::WaypointLibrary::clear()
{
    if (m_waypoints.isEmpty())
    {
        return;
    }

    beginRemoveRows({}, 0, static_cast<int>(m_waypoints.size()) - 1);
    m_waypoints.clear();
    m_entryIds.clear();
    endRemoveRows();
    emit waypointsChanged();
}


bool GeoMaps::WaypointLibrary::hasNearbyEntry(const GeoMaps::Waypoint &waypoint) const
{
    for (const auto &wp :  std::as_const(m_waypoints))
    {
        if (wp.isNear(waypoint))
        {
            return true;
        }
    }
    return false;
}


auto GeoMaps::WaypointLibrary::loadFromGeoJSON(QString fileName) -> QString
{
    if (fileName.isEmpty())
    {
        fileName = stdFileName;
    }

    QList<GeoMaps::Waypoint> newWaypoints;
    auto error = readGeoJSON(fileName, newWaypoints);
    if (!error.isEmpty())
    {
        return error;
    }
    setWaypoints(newWaypoints);
    return {};
}


auto GeoMaps::WaypointLibrary::import(const QString& fileName, bool skip) -> QString
{
    auto result = FileFormats::CUP(fileName).waypoints();
    if (result.isEmpty())
    {
        result = GeoMaps::GeoJSON::read(fileName);
    }
    if (result.isEmpty())
    {
        result = GeoMaps::GPX::read(fileName);
    }
    if (result.isEmpty())
    {
        auto pln = FileFormats::PLN(fileName);
        result.reserve(pln.waypoints().size());
        for(const auto& coordinate : pln.waypoints())
        {
            result += coordinate;
        }
    }
    if (result.isEmpty())
    {
        auto fpl = FileFormats::FPL(fileName);
        result.reserve(fpl.waypoints().size());
        for(const auto& coordinate : fpl.waypoints())
        {
            result += coordinate;
        }
    }
    if (result.isEmpty())
    {
        return tr("Error reading waypoints from file '%1'.").arg(fileName);
    }

    auto newWaypoints = m_waypoints;
    if (skip)
    {
        foreach(const auto& newWaypoint, result)
        {
            bool skipWaypoint = false;
            foreach(const auto& existingWaypoint, newWaypoints)
            {
                if (newWaypoint.isNear(existingWaypoint))
                {
                    skipWaypoint = true;
                    break;
                }
            }
            if (!skipWaypoint)
            {
                newWaypoints.append(newWaypoint);
            }
        }
    }
    else
    {
        newWaypoints += result;
    }
    setWaypoints(newWaypoints);
    return {};
}


bool GeoMaps::WaypointLibrary::remove(const GeoMaps::Waypoint &waypoint)
{
    auto const row = static_cast<int>(m_waypoints.indexOf(waypoint));
    if (row < 0)
    {
        return false;
    }

    beginRemoveRows({}, row, row);
    m_waypoints.removeAt(row);
    m_entryIds.removeAt(row);
    endRemoveRows();
    emit waypointsChanged();
    return true;
}


qsizetype GeoMaps::WaypointLibrary::removeEntries(const QStringList& entryIds)
{
    qsizetype removed = 0;
    // From the end, so that the rows of the remaining entries stay valid
    for (auto row = m_entryIds.size() - 1; row >= 0; --row)
    {
        if (!entryIds.contains(m_entryIds.at(row)))
        {
            continue;
        }
        beginRemoveRows({}, static_cast<int>(row), static_cast<int>(row));
        m_waypoints.removeAt(row);
        m_entryIds.removeAt(row);
        endRemoveRows();
        ++removed;
    }
    if (removed > 0)
    {
        emit waypointsChanged();
    }
    return removed;
}


bool GeoMaps::WaypointLibrary::replace(const GeoMaps::Waypoint& oldWaypoint, const GeoMaps::Waypoint& newWaypoint)
{
    if (!newWaypoint.isValid())
    {
        return false;
    }

    auto const row = static_cast<int>(m_waypoints.indexOf(oldWaypoint));
    if (row < 0)
    {
        return false;
    }

    if (oldWaypoint.name() == newWaypoint.name())
    {
        // The sorted position does not change
        m_waypoints[row] = newWaypoint;
        auto const idx = index(row);
        emit dataChanged(idx, idx, {WaypointRole, NameRole});
    }
    else
    {
        // Move the entry to its new sorted position, so that it keeps its
        // identity, and views (and a selection of rows) see a move rather
        // than a removal. newRow is the row in the list without the entry;
        // beginMoveRows() counts the destination in the list with it.
        auto const entryId = m_entryIds.at(row);
        auto newRow = insertionRow(newWaypoint.name());
        if (newRow > row)
        {
            // insertionRow() counted the entry itself, which lies before
            --newRow;
        }

        if (newRow == row)
        {
            m_waypoints[row] = newWaypoint;
        }
        else
        {
            auto const destination = (newRow > row) ? newRow + 1 : newRow;
            beginMoveRows({}, row, row, {}, destination);
            m_waypoints.removeAt(row);
            m_entryIds.removeAt(row);
            m_waypoints.insert(newRow, newWaypoint);
            m_entryIds.insert(newRow, entryId);
            endMoveRows();
        }
        auto const idx = index(newRow);
        emit dataChanged(idx, idx, {WaypointRole, NameRole});
    }
    emit waypointsChanged();
    return true;
}


auto GeoMaps::WaypointLibrary::save(QString fileName) const -> QString
{
    if (fileName.isEmpty())
    {
        fileName = stdFileName;
    }

    QString error;
    if (!FileFormats::DataFileAbstract::saveFileAtomically(fileName, GeoJSON(), &error))
    {
        return tr("Unable to write to file '%1': %2").arg(fileName, error);
    }
    return {};
}


auto GeoMaps::WaypointLibrary::toGpx(const QStringList& entryIds) const -> QByteArray
{
    QByteArray result;

    QXmlStreamWriter stream(&result);
    stream.setAutoFormatting(true);
    stream.writeStartDocument();

    stream.writeStartElement(QStringLiteral("gpx"));
    stream.writeAttribute(QStringLiteral("version"), QStringLiteral("1.1"));
    stream.writeAttribute(QStringLiteral("creator"), QStringLiteral("Enroute Flight Navigation"));
    stream.writeAttribute(QStringLiteral("xmlns"), QStringLiteral("http://www.topografix.com/GPX/1/1"));
    stream.writeAttribute(QStringLiteral("xmlns:xsi"), QStringLiteral("http://www.w3.org/2001/XMLSchema-instance"));

    stream.writeStartElement(QStringLiteral("metadata"));
    stream.writeTextElement(QStringLiteral("name"), QStringLiteral("Waypoint Library"));
    stream.writeEndElement(); // metadata

    for(const auto& _waypoint : waypointsFor(entryIds))
    {
        _waypoint.toGPX(stream);
    }

    stream.writeEndElement(); // gpx
    stream.writeEndDocument();

    return result;
}


//
// Private Methods
//

auto GeoMaps::WaypointLibrary::readGeoJSON(const QString& fileName, QList<GeoMaps::Waypoint>& waypoints) -> QString
{
    waypoints.clear();

    QFile file(fileName);
    auto success = file.open(QIODevice::ReadOnly);
    if (!success)
    {
        return tr("Cannot open file '%1' for reading.").arg(fileName);
    }
    auto fileContent = file.readAll();
    if (fileContent.isEmpty())
    {
        return tr("Cannot read data from file '%1'.").arg(fileName);
    }
    file.close();

    QJsonParseError parseError{};
    auto document = QJsonDocument::fromJson(fileContent, &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        return tr("Cannot parse file '%1'. Reason: %2.").arg(fileName, parseError.errorString());
    }

    const auto features = document.object()[QStringLiteral("features")];
    bool hasErrors = !features.isArray();
    const auto featureArray = features.toArray();
    for (const auto value : featureArray)
    {
        auto wp = GeoMaps::Waypoint(value.toObject());
        if (wp.isValid())
        {
            waypoints.append(wp);
        }
        else
        {
            hasErrors = true;
        }
    }
    if (hasErrors)
    {
        return tr("Cannot parse content of file '%1'.").arg(fileName);
    }
    return {};
}


bool GeoMaps::WaypointLibrary::loadStandardFile()
{
    if (!QFile::exists(stdFileName))
    {
        // Nothing has been saved yet
        return true;
    }

    QList<GeoMaps::Waypoint> newWaypoints;
    const auto error = readGeoJSON(stdFileName, newWaypoints);
    setWaypoints(newWaypoints);
    if (error.isEmpty())
    {
        return true;
    }

    // The file is damaged. Keep a copy before the file is overwritten.
    const auto timeStamp = QDateTime::currentDateTimeUtc().toString(u"yyyyMMddTHHmmssZ"_s);
    const QString backup = stdFileName + u"."_s + timeStamp + u".corrupt"_s;
    if (!QFile::copy(stdFileName, backup))
    {
        qWarning() << "WaypointLibrary:" << error << "- damaged file could not be copied to" << backup;
        m_loadError = tr("The file with your waypoint library could not be read completely, and it was not possible to make a backup copy. "
                         "In order to protect the file, changes to the waypoint library will not be saved.");
        return false;
    }
    qWarning() << "WaypointLibrary:" << error << "- damaged file copied to" << backup;

    if (newWaypoints.isEmpty())
    {
        m_loadError = tr("The file with your waypoint library could not be read. The waypoint library is now empty.");
    }
    else
    {
        m_loadError = tr("Some entries of your waypoint library could not be read and have been left out.");
    }
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    // The user has no access to the directory, so do not show the long path
    m_loadError += u" "_s + tr("A copy of the original file has been kept.");
#else
    m_loadError += u" "_s + tr("A copy of the original file has been kept as '%1'.").arg(QDir::toNativeSeparators(backup).toHtmlEscaped());
#endif

    // Replace the damaged file, so that the next start finds an intact one
    (void)save();
    return true;
}


void GeoMaps::WaypointLibrary::setWaypoints(QList<GeoMaps::Waypoint> waypoints)
{
    sortByName(waypoints);

    beginResetModel();
    m_waypoints = waypoints;
    assignNewEntryIds();
    endResetModel();
    emit waypointsChanged();
}


int GeoMaps::WaypointLibrary::insertionRow(const QString& name) const
{
    auto const it = std::ranges::upper_bound(m_waypoints, name, {}, &GeoMaps::Waypoint::name);
    return static_cast<int>(std::distance(m_waypoints.cbegin(), it));
}


void GeoMaps::WaypointLibrary::sortByName(QList<GeoMaps::Waypoint>& waypoints)
{
    std::ranges::stable_sort(waypoints, {}, &GeoMaps::Waypoint::name);
}


auto GeoMaps::WaypointLibrary::newEntryId() -> QString
{
    return QString::number(m_nextEntryId++);
}


void GeoMaps::WaypointLibrary::assignNewEntryIds()
{
    m_entryIds.clear();
    m_entryIds.reserve(m_waypoints.size());
    for (qsizetype i = 0; i < m_waypoints.size(); ++i)
    {
        m_entryIds.append(newEntryId());
    }
}


auto GeoMaps::WaypointLibrary::waypointsFor(const QStringList& entryIds) const -> QList<GeoMaps::Waypoint>
{
    if (entryIds.isEmpty())
    {
        return m_waypoints;
    }
    QList<GeoMaps::Waypoint> result;
    for (qsizetype row = 0; row < m_waypoints.size(); ++row)
    {
        if (entryIds.contains(m_entryIds.at(row)))
        {
            result.append(m_waypoints.at(row));
        }
    }
    return result;
}
