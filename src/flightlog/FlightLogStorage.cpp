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

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QVariant>

#include "config.h"
#include "flightlog/FlightLogStorage.h"

using namespace Qt::Literals::StringLiterals;


namespace {

// Single source of truth for the 'flights' table schema. The CREATE TABLE,
// INSERT, and SELECT statements are all generated from this list, and
// bindFlight()/loadAll() bind/read by column name (not position) — so unlike
// four independently hand-maintained lists, these can no longer drift apart.
// NOTE: this schema has shipped. Releases 3.5.0 to 3.5.16 created the table on
// every start, although the flight log was hidden. Every change to this list
// therefore needs a new schemaVersion, see below. A table without flights is
// then dropped and created anew by prepareSchema(), so nothing else is needed
// while releases hide the flight log. Once releases store flights, a change
// also needs a migration step in prepareSchema().
struct ColumnDef
{
    const char* name;
    const char* sqlType;
};

constexpr ColumnDef flightColumns[] = {
    {"uuid", "TEXT PRIMARY KEY"},
    {"departureICAO", "TEXT"},
    {"arrivalICAO", "TEXT"},
    {"offBlockTime", "TEXT"},
    {"startTime", "TEXT"},
    {"landingTime", "TEXT"},
    {"onBlockTime", "TEXT"},
    {"pilotName", "TEXT"},
    {"aircraftCallsign", "TEXT"},
    {"comments", "TEXT"},
    {"landingCount", "INTEGER"},
    {"departureLat", "REAL"},
    {"departureLon", "REAL"},
    {"arrivalLat", "REAL"},
    {"arrivalLon", "REAL"},
    {"trackFile", "TEXT"},
};

// Version of the database schema. The database file stores it as PRAGMA
// user_version, which is 0 in a file that never set it.
//
//  0: Releases 3.5.0 to 3.5.16, and all builds before versions were stored.
//  1: Same columns as version 0. First version that is stored in the file.
//
// Increase the number with every change to flightColumns, and describe the
// change here.
constexpr int schemaVersion = 1;

// Result of opening the database
enum class OpenResult : quint8 {
    Ok,         // The database is open, and its schema is current
    CannotOpen, // Opening failed for a reason that is not in the file's content
    Damaged,    // The file is not a usable SQLite database
    TooNew,     // A later version of the app has written the file
};

QString createTableStatement()
{
    QStringList columns;
    for (const auto& col : flightColumns) {
        columns << QString::fromLatin1(col.name) + u" "_s + QString::fromLatin1(col.sqlType);
    }
    return u"CREATE TABLE IF NOT EXISTS flights ("_s + columns.join(u", "_s) + u")"_s;
}

QString selectStatement()
{
    QStringList columns;
    for (const auto& col : flightColumns) {
        columns << QString::fromLatin1(col.name);
    }
    return u"SELECT "_s + columns.join(u", "_s) + u" FROM flights"_s;
}

// Insert a row, or overwrite it in place if its uuid already exists.
QString upsertStatement()
{
    QStringList columns;
    QStringList placeholders;
    QStringList updates;
    for (const auto& col : flightColumns) {
        const auto name = QString::fromLatin1(col.name);
        columns << name;
        placeholders << u":"_s + name;
        if (name != u"uuid"_s) {
            updates << name + u"=excluded."_s + name;
        }
    }
    return u"INSERT INTO flights ("_s + columns.join(u", "_s) + u") VALUES ("_s + placeholders.join(u", "_s) + u") "
           u"ON CONFLICT(uuid) DO UPDATE SET "_s + updates.join(u", "_s);
}

// True if the error says that the content of the database file is unusable.
// Other errors (file locked, no permission, disk full, …) say nothing about
// the content, and the file must be left alone then.
bool isDamage(const QSqlError& error)
{
    // The driver reports the extended result code of SQLite. The low byte is
    // the primary result code.
    constexpr int SQLITE_CORRUPT = 11;
    constexpr int SQLITE_NOTADB = 26;
    const int code = error.nativeErrorCode().toInt() & 0xff;
    return (code == SQLITE_CORRUPT) || (code == SQLITE_NOTADB);
}

// Bring the schema of the open database db to schemaVersion. If the result is
// not Ok, the database is unchanged; 'reason' then holds the error text,
// except for TooNew.
OpenResult prepareSchema(QSqlDatabase& db, QString& reason)
{
    QSqlError error;

    // Run one statement. If 'value' is given, store the first column of the
    // first row there.
    auto run = [&db, &error](const QString& statement, QVariant* value = nullptr) {
        QSqlQuery query(db);
        if (query.exec(statement) && ((value == nullptr) || query.next())) {
            if (value != nullptr) {
                *value = query.value(0);
            }
            return true;
        }
        error = query.lastError();
        return false;
    };
    auto failure = [&error, &reason]() {
        reason = error.text();
        return isDamage(error) ? OpenResult::Damaged : OpenResult::CannotOpen;
    };

    // SQLite reads the file lazily: QSqlDatabase::open() succeeds for any
    // readable file. This is the first statement that looks at the content.
    QVariant value;
    if (!run(u"PRAGMA user_version"_s, &value)) {
        return failure();
    }
    const int version = value.toInt();
    if (version > schemaVersion) {
        return OpenResult::TooNew;
    }
    if (version == schemaVersion) {
        return OpenResult::Ok;
    }

    // The file is new, or it has an older schema.
    auto update = [&run, version]() {
        QVariant count;
        if (!run(u"SELECT count(*) FROM sqlite_master WHERE type = 'table' AND name = 'flights'"_s, &count)) {
            return false;
        }
        bool hasFlights = false;
        if (count.toInt() > 0) {
            if (!run(u"SELECT EXISTS (SELECT 1 FROM flights)"_s, &count)) {
                return false;
            }
            hasFlights = (count.toInt() != 0);
        }

        if (hasFlights) {
            // Migrate the table step by step, oldest version first.
            //
            // Version 0 → 1: the columns are the same, so there is nothing to
            // do.
            //
            // Add the steps for later versions here, for instance
            //
            //   if ((version < 2) && !run(u"ALTER TABLE flights ADD COLUMN …"_s)) {
            //       return false;
            //   }
            Q_UNUSED(version)
        } else {
            // There are no flights to keep. Drop the table, so that it is
            // created with the current columns. This is the case for every
            // installation of the releases 3.5.0 to 3.5.16.
            if (!run(u"DROP TABLE IF EXISTS flights"_s)) {
                return false;
            }
        }

        return run(createTableStatement()) && run(u"PRAGMA user_version = %1"_s.arg(schemaVersion));
    };

    if (!db.transaction()) {
        error = db.lastError();
        return failure();
    }
    if (!update()) {
        db.rollback();
        return failure();
    }
    if (!db.commit()) {
        error = db.lastError();
        db.rollback();
        return failure();
    }
    return OpenResult::Ok;
}

// Close the connection and remove it. QSqlDatabase::database() opens a closed
// connection again, so a connection that must not be used has to be removed.
void closeConnection(const QString& connectionName)
{
    QSqlDatabase::database(connectionName, false).close();
    QSqlDatabase::removeDatabase(connectionName);
}

// Open the database file under the given connection name and prepare its
// schema. If the result is not Ok, the connection does not exist afterwards;
// 'reason' is set as in prepareSchema().
OpenResult openConnection(const QString& connectionName, const QString& fileName, QString& reason)
{
    auto result = OpenResult::CannotOpen;
    {
        auto db = QSqlDatabase::addDatabase(u"QSQLITE"_s, connectionName);
        db.setDatabaseName(fileName);
        if (db.open()) {
            result = prepareSchema(db, reason);
        } else {
            reason = db.lastError().text();
        }
    } // db destroyed here, so that closeConnection() is not called while a
      // QSqlDatabase referring to this connection is still alive.

    if (result != OpenResult::Ok) {
        closeConnection(connectionName);
    }
    return result;
}

} // namespace


Flightlog::FlightLogStorage::FlightLogStorage(QObject* parent)
    : QObject(parent)
    , m_databaseConnectionName(u"Flightlog::FlightLogStorage %1"_s.arg(QRandomGenerator::global()->generate()))
{
    // Builds without the flight log must not create or change user data for a
    // feature that the user cannot see. Without a database connection,
    // loadAll() returns an empty list and every write fails.
    if (FLIGHTLOG != 0) {
        openDatabase();
    }
}


Flightlog::FlightLogStorage::~FlightLogStorage()
{
    closeConnection(m_databaseConnectionName);
}


void Flightlog::FlightLogStorage::openDatabase()
{
    // SQLite does not create directories, and nothing guarantees that another
    // component has created this one already.
    QDir().mkpath(QFileInfo(m_dbFileName).absolutePath());

    QString reason;
    switch (openConnection(m_databaseConnectionName, m_dbFileName, reason)) {
    case OpenResult::Ok:
        return;
    case OpenResult::Damaged:
        resetDamagedDatabase(reason);
        return;
    case OpenResult::TooNew:
        reportError(tr("The flight log was saved by a newer version of this app and cannot be used with this version. "
                       "Changes to the flight log cannot be saved."));
        return;
    case OpenResult::CannotOpen:
        reportOpenError(reason);
        return;
    }
}


void Flightlog::FlightLogStorage::resetDamagedDatabase(const QString& reason)
{
    closeConnection(m_databaseConnectionName);

    const QString ts = QDateTime::currentDateTimeUtc().toString(u"yyyyMMddTHHmmssZ"_s);
    const QString backup = m_dbFileName + u"."_s + ts + u".corrupt"_s;
    if (!QFile::rename(m_dbFileName, backup)) {
        qWarning() << "FlightLogStorage:" << reason << "- damaged file could not be renamed to" << backup;
        reportOpenError(reason);
        return;
    }
    qWarning() << "FlightLogStorage:" << reason << "- damaged file renamed to" << backup;

    QString newReason;
    if (openConnection(m_databaseConnectionName, m_dbFileName, newReason) != OpenResult::Ok) {
        reportOpenError(newReason);
        return;
    }
    reportError(tr("The flight log file could not be read and has been reset (%1). "
                   "Your previous flight log data is no longer available.")
               .arg(reason));
}


void Flightlog::FlightLogStorage::reportError(const QString& message)
{
    // Queued so it's safe to call from the constructor: FlightLog connects to
    // this signal in its own constructor body, which runs after this object
    // (a member) has been fully constructed but before the queued event is
    // dispatched.
    QMetaObject::invokeMethod(this, [this, message]() {
        emit saveError(message);
    }, Qt::QueuedConnection);
}


void Flightlog::FlightLogStorage::reportOpenError(const QString& reason)
{
    reportError(tr("The flight log could not be opened. Changes to the flight log cannot be saved. Reason: %1").arg(reason));
}


void Flightlog::FlightLogStorage::reportWriteError(const QString& reason)
{
    reportError(tr("The change could not be saved, so the flight log was not changed. Reason: %1").arg(reason));
}


void Flightlog::FlightLogStorage::bindFlight(QSqlQuery& query, const Flight& flight)
{
    query.bindValue(u":uuid"_s, flight.uuid().toString(QUuid::WithoutBraces));
    query.bindValue(u":departureICAO"_s, flight.departureICAO());
    query.bindValue(u":arrivalICAO"_s, flight.arrivalICAO());
    query.bindValue(u":offBlockTime"_s, flight.offBlockTime().isValid() ? flight.offBlockTime().toUTC().toString(Qt::ISODate) : QString());
    query.bindValue(u":startTime"_s, flight.startTime().isValid() ? flight.startTime().toUTC().toString(Qt::ISODate) : QString());
    query.bindValue(u":landingTime"_s, flight.landingTime().isValid() ? flight.landingTime().toUTC().toString(Qt::ISODate) : QString());
    query.bindValue(u":onBlockTime"_s, flight.onBlockTime().isValid() ? flight.onBlockTime().toUTC().toString(Qt::ISODate) : QString());
    query.bindValue(u":pilotName"_s, flight.pilotName());
    query.bindValue(u":aircraftCallsign"_s, flight.aircraftCallsign());
    query.bindValue(u":comments"_s, flight.comments());
    query.bindValue(u":landingCount"_s, flight.landingCount());
    if (flight.departureCoordinate().isValid()) {
        query.bindValue(u":departureLat"_s, flight.departureCoordinate().latitude());
        query.bindValue(u":departureLon"_s, flight.departureCoordinate().longitude());
    } else {
        query.bindValue(u":departureLat"_s, QVariant());
        query.bindValue(u":departureLon"_s, QVariant());
    }
    if (flight.arrivalCoordinate().isValid()) {
        query.bindValue(u":arrivalLat"_s, flight.arrivalCoordinate().latitude());
        query.bindValue(u":arrivalLon"_s, flight.arrivalCoordinate().longitude());
    } else {
        query.bindValue(u":arrivalLat"_s, QVariant());
        query.bindValue(u":arrivalLon"_s, QVariant());
    }
    query.bindValue(u":trackFile"_s, flight.trackFile());
}


auto Flightlog::FlightLogStorage::readFlights(const QSqlDatabase& db, QList<Flight>& result) -> QSqlError
{
    QSqlQuery query(db);
    if (!query.exec(selectStatement())) {
        return query.lastError();
    }

    while (query.next()) {
        Flight f(QUuid::fromString(query.value(u"uuid"_s).toString()));
        f.setDepartureICAO(query.value(u"departureICAO"_s).toString());
        f.setArrivalICAO(query.value(u"arrivalICAO"_s).toString());

        const auto offBlockTimeStr = query.value(u"offBlockTime"_s).toString();
        if (!offBlockTimeStr.isEmpty()) {
            f.setOffBlockTime(QDateTime::fromString(offBlockTimeStr, Qt::ISODate));
        }
        const auto startTimeStr = query.value(u"startTime"_s).toString();
        if (!startTimeStr.isEmpty()) {
            f.setStartTime(QDateTime::fromString(startTimeStr, Qt::ISODate));
        }
        const auto landingTimeStr = query.value(u"landingTime"_s).toString();
        if (!landingTimeStr.isEmpty()) {
            f.setLandingTime(QDateTime::fromString(landingTimeStr, Qt::ISODate));
        }
        const auto onBlockTimeStr = query.value(u"onBlockTime"_s).toString();
        if (!onBlockTimeStr.isEmpty()) {
            f.setOnBlockTime(QDateTime::fromString(onBlockTimeStr, Qt::ISODate));
        }

        f.setPilotName(query.value(u"pilotName"_s).toString());
        f.setAircraftCallsign(query.value(u"aircraftCallsign"_s).toString());
        f.setComments(query.value(u"comments"_s).toString());
        f.setLandingCount(query.value(u"landingCount"_s).toInt());

        if (!query.value(u"departureLat"_s).isNull() && !query.value(u"departureLon"_s).isNull()) {
            f.setDepartureCoordinate(QGeoCoordinate(query.value(u"departureLat"_s).toDouble(), query.value(u"departureLon"_s).toDouble()));
        }
        if (!query.value(u"arrivalLat"_s).isNull() && !query.value(u"arrivalLon"_s).isNull()) {
            f.setArrivalCoordinate(QGeoCoordinate(query.value(u"arrivalLat"_s).toDouble(), query.value(u"arrivalLon"_s).toDouble()));
        }

        // Path-traversal guard against untrusted trackFile values lives in
        // Flight::setTrackFile() itself.
        f.setTrackFile(query.value(u"trackFile"_s).toString());

        result.append(std::move(f));
    }

    // next() also returns false if reading fails midway.
    return query.lastError();
}


auto Flightlog::FlightLogStorage::loadAll() -> QList<Flight>
{
    QList<Flight> result;
    QSqlError error;
    {
        auto db = QSqlDatabase::database(m_databaseConnectionName);
        if (!db.isOpen()) {
            // Nothing to report: either this build has no flight log, or
            // openDatabase() has failed and has reported that.
            return result;
        }
        error = readFlights(db, result);
    } // db destroyed here, see openConnection()

    if (!error.isValid()) {
        return result;
    }
    if (isDamage(error)) {
        resetDamagedDatabase(error.text());
    } else {
        reportError(tr("The flight log could not be read. Reason: %1").arg(error.text()));
    }
    return {};
}


bool Flightlog::FlightLogStorage::upsert(const Flight& flight, QString* error)
{
    auto fail = [this, error](const QString& reason) {
        if (error != nullptr) {
            *error = reason;
        } else {
            reportWriteError(reason);
        }
        return false;
    };

    auto db = QSqlDatabase::database(m_databaseConnectionName);
    if (!db.isOpen()) {
        return fail(tr("The flight log database is not open."));
    }

    QSqlQuery query(db);
    query.prepare(upsertStatement());
    bindFlight(query, flight);
    if (!query.exec()) {
        return fail(query.lastError().text());
    }
    return true;
}


bool Flightlog::FlightLogStorage::upsertMany(const QList<Flight>& flights)
{
    if (flights.isEmpty()) {
        return true;
    }

    auto db = QSqlDatabase::database(m_databaseConnectionName);
    if (!db.isOpen()) {
        reportWriteError(tr("The flight log database is not open."));
        return false;
    }

    if (!db.transaction()) {
        reportWriteError(db.lastError().text());
        return false;
    }

    QSqlQuery query(db);
    query.prepare(upsertStatement());
    for (const auto& flight : flights) {
        bindFlight(query, flight);
        if (!query.exec()) {
            db.rollback();
            reportWriteError(query.lastError().text());
            return false;
        }
    }

    if (!db.commit()) {
        db.rollback();
        reportWriteError(db.lastError().text());
        return false;
    }
    return true;
}


bool Flightlog::FlightLogStorage::remove(const QUuid& uuid)
{
    auto db = QSqlDatabase::database(m_databaseConnectionName);
    if (!db.isOpen()) {
        reportWriteError(tr("The flight log database is not open."));
        return false;
    }

    QSqlQuery query(db);
    query.prepare(u"DELETE FROM flights WHERE uuid = ?"_s);
    query.addBindValue(uuid.toString(QUuid::WithoutBraces));
    if (!query.exec()) {
        reportWriteError(query.lastError().text());
        return false;
    }
    return true;
}


bool Flightlog::FlightLogStorage::removeMany(const QList<QUuid>& uuids)
{
    if (uuids.isEmpty()) {
        return true;
    }

    auto db = QSqlDatabase::database(m_databaseConnectionName);
    if (!db.isOpen()) {
        reportWriteError(tr("The flight log database is not open."));
        return false;
    }

    if (!db.transaction()) {
        reportWriteError(db.lastError().text());
        return false;
    }

    QSqlQuery query(db);
    query.prepare(u"DELETE FROM flights WHERE uuid = ?"_s);
    for (const auto& uuid : uuids) {
        query.addBindValue(uuid.toString(QUuid::WithoutBraces));
        if (!query.exec()) {
            db.rollback();
            reportWriteError(query.lastError().text());
            return false;
        }
    }

    if (!db.commit()) {
        db.rollback();
        reportWriteError(db.lastError().text());
        return false;
    }
    return true;
}


bool Flightlog::FlightLogStorage::removeAll()
{
    auto db = QSqlDatabase::database(m_databaseConnectionName);
    if (!db.isOpen()) {
        reportWriteError(tr("The flight log database is not open."));
        return false;
    }

    QSqlQuery query(db);
    if (!query.exec(u"DELETE FROM flights"_s)) {
        reportWriteError(query.lastError().text());
        return false;
    }
    return true;
}
