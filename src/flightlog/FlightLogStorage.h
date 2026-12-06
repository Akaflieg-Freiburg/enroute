/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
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

#include <QObject>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>

#include "flightlog/Flight.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

/*! \brief SQLite-backed storage for the flight log
 *
 *  Owns the app's user-data SQLite database (userdata.db, shared with other
 *  user data that may be added later, e.g. an aircraft list) and persists
 *  the 'flights' table within it.
 *
 *  The database file stores the version of its schema. A file with an older
 *  schema is updated when it is opened; a file that a newer version of the
 *  app has written is not used. A damaged file is renamed and replaced by an
 *  empty database.
 *
 *  In builds without the flight log (CMake option FLIGHTLOG) this class never
 *  touches the database file: loadAll() returns an empty list, and all write
 *  methods fail.
 *
 *  Per-operation persistence: each method here writes only the row(s) it
 *  names, rather than reconciling the whole table against an in-memory list.
 *  FlightLog still keeps its own in-memory QList<Flight> (the app's dataset
 *  is small enough that this costs nothing, and most of FlightLog's logic —
 *  sorting, uuid lookups, export selection — is naturally list-shaped); this
 *  class exists purely to keep the on-disk copy in sync with each individual
 *  change as it happens.
 */
class FlightLogStorage : public QObject
{
    Q_OBJECT

public:
    /*! \brief Standard constructor
     *
     *  Opens (creating if necessary) the userdata.db SQLite database and
     *  ensures the 'flights' table schema exists and is current. Does nothing
     *  in builds without the flight log.
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightLogStorage(QObject* parent);

    /*! \brief Standard destructor */
    ~FlightLogStorage() override;

    /*! \brief Load all flights from the database
     *
     *  If the database file turns out to be damaged, this method renames it
     *  and continues with an empty database.
     *
     *  @returns All flights currently stored, in unspecified order. An empty
     *  list if the flights cannot be read.
     */
    [[nodiscard]] auto loadAll() -> QList<Flight>;

    /*! \brief Insert a flight, or update it if its uuid already exists
     *
     *  @param flight The flight to persist
     *  @param error If this is not null, the caller takes over the report of
     *  a failure: saveError() is not emitted then, and the reason of the
     *  failure is written to *error instead.
     *  @returns True on success
     */
    bool upsert(const Flight& flight, QString* error = nullptr);

    /*! \brief Insert or update multiple flights, in one transaction
     *
     *  @param flights The flights to persist
     *  @returns True on success
     */
    bool upsertMany(const QList<Flight>& flights);

    /*! \brief Delete a flight by uuid
     *
     *  Does nothing (and still returns true) if no row with this uuid exists.
     *
     *  @param uuid The uuid of the flight to delete
     *  @returns True on success
     */
    bool remove(const QUuid& uuid);

    /*! \brief Delete multiple flights by uuid, in one transaction
     *
     *  @param uuids The uuids of the flights to delete
     *  @returns True on success
     */
    bool removeMany(const QList<QUuid>& uuids);

    /*! \brief Delete every flight
     *
     *  @returns True on success
     */
    bool removeAll();

signals:
    /*! \brief Emitted when a database operation fails
     *
     *  Always delivered via a queued connection, so it is safe to emit
     *  from the constructor (before any signal connections exist yet).
     *
     *  @param message Human-readable error description. It says what
     *  happened to the flight log and can be shown to the user as it is.
     */
    void saveError(const QString& message);

private:
    Q_DISABLE_COPY_MOVE(FlightLogStorage)

    // Open the database connection and ensure the schema exists and is
    // current. Reports an error if the database cannot be used; there is no
    // database connection then.
    void openDatabase();

    // Close the connection, rename the damaged database file aside with a
    // timestamp suffix, open a new database and report what happened. 'reason'
    // is the error that showed the damage.
    void resetDamagedDatabase(const QString& reason);

    // Read all flights into 'result'. Returns the error if reading fails, and
    // an invalid QSqlError otherwise.
    [[nodiscard]] static auto readFlights(const QSqlDatabase& db, QList<Flight>& result) -> QSqlError;

    // Emit saveError() via a queued connection, safe to call from the constructor.
    // Const so it can also be called from loadAll(); emitting a signal doesn't
    // change any observable state of this object.
    void reportError(const QString& message);

    // Report that the database cannot be opened
    void reportOpenError(const QString& reason);

    // Report a failed write. The message says that the flight log was not
    // changed: the write operations change nothing on failure, and FlightLog
    // changes its list only after a successful write.
    void reportWriteError(const QString& reason);

    // Bind all fields of a flight to a prepared INSERT query, in column order
    static void bindFlight(QSqlQuery& query, const Flight& flight);

    QString m_databaseConnectionName;

    const QString m_dbFileName {QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/userdata.db"_s};
};

} // namespace Flightlog
