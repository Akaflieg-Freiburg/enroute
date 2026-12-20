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

#pragma once

#include <QAbstractListModel>
#include <QQmlEngine>
#include <QStandardPaths>

#include "GlobalObject.h"
#include "geomaps/Waypoint.h"

namespace GeoMaps
{

    /*! \brief Library of user-defined waypoints
     *
     *  This class holds the list of user-defined waypoints, sorted by name, and
     *  exposes it as a list model with the roles 'waypoint', 'name' and
     *  'entryId'. The
     *  library is loaded from a GeoJSON file on construction and saved every
     *  time that a change is made.
     *
     *  Changes are announced with row-granular model signals, so that views
     *  bound to this model update incrementally, and with the coarse signal
     *  waypointsChanged() for consumers of the property 'waypoints'. In QML,
     *  bind a view to this singleton through a NameFilterProxyModel.
     */

    class WaypointLibrary : public QAbstractListModel
    {
        Q_OBJECT
        QML_ELEMENT
        QML_SINGLETON

    public:
        /*! \brief Creates a new waypoint library
         *
         * This constructor creates a new WaypointLibrary instance. The library
         * is loaded from a GeoJSON file whose name is found in the private
         * member stdFileName. If that file is damaged, the library contains
         * the waypoints that could be read, a copy of the file is kept, and
         * loadError() describes the problem.
         *
         * @param parent The standard QObject parent
         */
        explicit WaypointLibrary(QObject *parent = nullptr);

        // No default constructor, important for QML singleton
        explicit WaypointLibrary() = delete;

        // factory function for QML singleton
        static GeoMaps::WaypointLibrary* create(QQmlEngine* /*unused*/, QJSEngine* /*unused*/)
        {
            return GlobalObject::waypointLibrary();
        }

        ~WaypointLibrary() override = default;

        /*! \brief Model roles */
        enum Role : int {
            /*! \brief The waypoint, of type GeoMaps::Waypoint */
            WaypointRole = Qt::UserRole + 1,

            /*! \brief Name of the waypoint, a QString */
            NameRole,

            /*! \brief Identity of the library entry, a QString
             *
             *  The identity is assigned when the entry is added or the
             *  library is loaded, and kept when the entry is edited with
             *  replace(). It is not stored in the file, so it changes
             *  between runs of the app. It identifies an entry among equal
             *  waypoints, for instance in a selection of rows.
             */
            EntryIdRole
        };
        Q_ENUM(Role)


        //
        // Properties
        //

        /*! \brief List of waypoints
         *
         *  This property holds the list of waypoints, in alphabetical order
         */
        Q_PROPERTY(QList<GeoMaps::Waypoint> waypoints READ waypoints NOTIFY waypointsChanged)

        /*! \brief List of waypoints
         *
         *  This property holds the list of waypoints, in alphabetical order.
         */
        Q_PROPERTY(QByteArray GeoJSON READ GeoJSON NOTIFY waypointsChanged)


        //
        // Getter Methods
        //

        /*! \brief Getter function for property with the same name
         *
         * @returns Property waypoints
         */
        [[nodiscard]] QList<GeoMaps::Waypoint> waypoints() const
        {
            return m_waypoints;
        }

        /*! \brief Getter function for property with the same name
         *
         * @returns Property GeoJSON
         */
        [[nodiscard]] QByteArray GeoJSON() const
        {
            return toGeoJSON();
        }


        //
        // Model API
        //

        /*! \brief Re-implemented from QAbstractListModel
         *
         *  @param parent Parent index, invalid for the list itself
         *
         *  @returns Number of waypoints, or zero for a valid parent
         */
        [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;

        /*! \brief Re-implemented from QAbstractListModel
         *
         *  @param index Model index
         *
         *  @param role One of the roles in WaypointLibrary::Role
         *
         *  @returns Data for the role, or an invalid QVariant
         */
        [[nodiscard]] QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

        /*! \brief Re-implemented from QAbstractListModel
         *
         *  @returns Names of the roles in WaypointLibrary::Role
         */
        [[nodiscard]] QHash<int, QByteArray> roleNames() const override;


        //
        // Methods
        //

        /*! \brief Adds a waypoint to the library
         *
         *  @param waypoint Waypoint to be added. If that waypoint is invalid,
         *  this method will not do anything
         */
        Q_INVOKABLE void add(const GeoMaps::Waypoint &waypoint);

        /*! \brief Clears the waypoint library */
        Q_INVOKABLE void clear();

        /*! \brief Checks if library contains an given waypoint
         *
         * @param waypoint Waypoint
         *
         * @returns True if an exact copy of the waypoint is found in the
         * library
         */
        [[nodiscard]] Q_INVOKABLE bool contains(const GeoMaps::Waypoint &waypoint) const
        {
            return m_waypoints.contains(waypoint);
        }

        /*! \brief Check if the library contains a waypoint near to a given one
         *
         *  The method checks proximity with the method GeoMaps::Waypoint::isNear
         *
         *  @param waypoint Waypoint
         *
         *  @returns True if yes
         */
        [[nodiscard]] Q_INVOKABLE bool hasNearbyEntry(const GeoMaps::Waypoint& waypoint) const;

        /*! \brief Import waypoints into the library
         *
         *  This method reads waypoints from a file and adds them to the library.
         *
         *  @param fileName Name of file to import. Must be in CUP, GPX or GeoJSON format.
         *
         *  @param skip If true, skip over waypoints that already exist in the library
         *
         *  @return Human-readable error message, or an empty string on success
         */
        [[nodiscard]] Q_INVOKABLE QString import(const QString& fileName, bool skip);

        /*! \brief Problem found when the library was loaded on construction
         *
         * @returns Human-readable, translated description of the problem, or
         * an empty string if there was none. The string may contain HTML
         * entities.
         */
        [[nodiscard]] QString loadError() const { return m_loadError; }

        /*! \brief Read from file
         *
         * Reads the library from a file in GeoJSON format. On sucess, the
         * current library is replaced in full. On error, the current library is
         * not touched at all.
         *
         * @param fileName File name. If emty, a standard file name will be
         * used, in QStandardPaths::AppDataLocation. See the private member
         * stdFileName for details.
         *
         * @returns An empty string on success and a human-readable tranlated
         * error message otherwise.
         */
        [[nodiscard]] Q_INVOKABLE QString loadFromGeoJSON(QString fileName = {});

        /*! \brief Remove waypoint
         *
         * Removes the first waypoint from the list that matches the given
         * waypoint exactly. If no waypoint matches, this method does nothing.
         *
         * @param waypoint Waypoint to be removed
         *
         * @returns True if a waypoint has indeed been removed.
         */
        Q_INVOKABLE bool remove(const GeoMaps::Waypoint &waypoint);

        /*! \brief Remove entries
         *
         *  Removes the entries with the given identities, see EntryIdRole.
         *  Identities that are not in the library are ignored.
         *
         *  @param entryIds Identities of the entries to be removed
         *
         *  @returns Number of entries removed
         */
        Q_INVOKABLE qsizetype removeEntries(const QStringList& entryIds);

        /*! \brief Replace waypoint
         *
         * Replaces the first waypoint from the list that matches the given
         * oldWaypoint exactly. If no waypoint matches, this method does
         * nothing.
         *
         * @param oldWaypoint Waypoint that shall be replaced
         *
         * @param newWaypoint Waypoint replacement. If this waypoint is invalid,
         * the method returns immediately and does nothing.
         *
         * @returns True if a waypoint has indeed been replaced.
         */
        Q_INVOKABLE bool replace(const GeoMaps::Waypoint &oldWaypoint, const GeoMaps::Waypoint &newWaypoint);

        /*! \brief Save to file
         *
         * Saves the library in GeoJSON format.
         *
         * @param fileName File name. If emty, a standard file name will be
         * used, in QStandardPaths::AppDataLocation. See the private member
         * stdFileName for details.
         *
         * @returns An empty string on success and a human-readable tranlated
         * error message otherwise.
         */
        [[nodiscard]] Q_INVOKABLE QString save(QString fileName = {}) const;

        /*! \brief Serialize into GeoJSON document
         *
         * @param entryIds Identities of the entries to include, see
         * EntryIdRole. If empty, the whole library is included.
         *
         * @returns QByteArray containing a GeoJSON document, in the format
         * of the library file
         */
        [[nodiscard]] Q_INVOKABLE QByteArray toGeoJSON(const QStringList& entryIds = {}) const;

        /*! \brief Serialize into GPX document
         *
         * This method serialises the library as a GPX document. The
         * document conforms to the specification outlined
         * [here](https://www.topografix.com/gpx.asp)
         *
         * @param entryIds Identities of the entries to include, see
         * EntryIdRole. If empty, the whole library is included.
         *
         * @returns QByteArray containing GPX data describing the waypoints
         */
        [[nodiscard]] Q_INVOKABLE QByteArray toGpx(const QStringList& entryIds = {}) const;

    signals:
        /*! \brief Notification signal for the property with the same name
         *
         *  This coarse signal is emitted after every change, following the
         *  row-granular model signals.
         */
        void waypointsChanged();

    private:
        Q_DISABLE_COPY_MOVE(WaypointLibrary)

        // Reads waypoints from a GeoJSON file. Returns an empty string on
        // success and a human-readable, translated error message otherwise. On
        // error, the list contains those waypoints that could be read.
        [[nodiscard]] static QString readGeoJSON(const QString& fileName, QList<GeoMaps::Waypoint>& waypoints);

        // Loads the library from stdFileName. If the file is damaged, loads
        // what can be read, keeps a copy of the file and sets m_loadError.
        // Returns false if the file must not be overwritten, because it is
        // damaged and could not be copied.
        [[nodiscard]] bool loadStandardFile();

        // Replaces the content of the library. The list need not be sorted.
        void setWaypoints(QList<GeoMaps::Waypoint> waypoints);

        // Row at which a waypoint with the given name is to be inserted, so
        // that m_waypoints stays sorted by name
        [[nodiscard]] int insertionRow(const QString& name) const;

        // Sorts a list of waypoints by name
        static void sortByName(QList<GeoMaps::Waypoint>& waypoints);

        // A new identity for a library entry, see EntryIdRole
        [[nodiscard]] QString newEntryId();

        // Assigns new identities to all entries. Call between
        // beginResetModel() and endResetModel().
        void assignNewEntryIds();

        // Waypoints of the entries with the given identities, in library
        // order; all waypoints if entryIds is empty
        [[nodiscard]] QList<GeoMaps::Waypoint> waypointsFor(const QStringList& entryIds) const;

        // Standard file name for save() and loadFromGeoJGON() methods
        QString stdFileName{QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + "/waypoint library.geojson"};

        // See loadError()
        QString m_loadError;

        // Acutual list of waypoints, sorted by name
        QList<GeoMaps::Waypoint> m_waypoints;

        // Identities of the entries, parallel to m_waypoints
        QStringList m_entryIds;

        // Counter for newEntryId()
        quint64 m_nextEntryId {1};
    };

} // namespace GeoMaps
