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

#include <QDateTime>
#include <QGeoPath>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>
#include <QTimeZone>

#include <limits>

#include "GlobalObject.h"
#include "GlobalSettings.h"
#include "fileFormats/DataFileAbstract.h"
#include "geomaps/GeoMapProvider.h"
#include "geomaps/Waypoint.h"
#include "flightlog/FlightDetector.h"
#include "flightlog/FlightLog.h"
#include "flightlog/FlightLogBackground.h"
#include "flightlog/FlightLogExportForeFlight.h"
#include "flightlog/FlightLogExportJSON.h"
#include "flightlog/FlightLogStorage.h"
#include "flightlog/FlightRecorder.h"
#include "flightlog/FlightSession.h"
#include "navigation/Navigator.h"
#include "positioning/PositionProvider.h"

using namespace Qt::Literals::StringLiterals;



//
// Constructors and destructors
//

Flightlog::FlightLog::FlightLog(QObject *parent)
    : GlobalObject(parent)
    , m_model(new FlightLogModel(this))
    , m_recorder(std::make_unique<FlightRecorder>(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/tracks"_s, this))
    , m_storage(std::make_unique<FlightLogStorage>(this))
    // The cast is made here because FlightSession::Host is a private base
    , m_session(std::make_unique<FlightSession>(static_cast<FlightSession::Host*>(this), m_recorder.get(), &FlightLog::lookupAirfield,
                                                QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), this))
    , m_background(std::make_unique<FlightLogBackground>(this))
{
    connect(m_storage.get(), &FlightLogStorage::saveError, this, &FlightLog::saveError);

    // Every change of the model is a change of the flight log
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::modelReset, this, &FlightLog::flightsChanged);

    load();

    // Takeoff and landing, as the session reports them. The session writes
    // the flights to the log; what is left to do here is to tell the pilot
    // and to choose what the map shows.
    connect(m_session.get(), &FlightSession::detectionStateChanged, this, &FlightLog::onDetectionStateChanged);
    connect(m_session.get(), &FlightSession::takeoffDetected, this, &FlightLog::onTakeoffDetected);
    connect(m_session.get(), &FlightSession::flightCompleted, this, &FlightLog::onFlightCompleted);
    connect(m_session.get(), &FlightSession::landingDetected, this, &FlightLog::onLandingDetected);
    connect(m_session.get(), &FlightSession::trackNotSaved, this, [this](const QString& departureICAO) {
        emit saveError(tr("The GPS track of the flight from %1 could not be saved. The flight is in the log without a track.").arg(departureICAO));
    });
    connect(m_session.get(), &FlightSession::flightNotSaved, this, [this](const QString& departureICAO, const QString& reason) {
        if (departureICAO.isEmpty()) {
            emit saveError(tr("The flight could not be saved in the flight log. "
                              "The app keeps the flight and tries again to save it. Reason: %1")
                               .arg(reason));
        } else {
            emit saveError(tr("The flight from %1 could not be saved in the flight log. "
                              "The app keeps the flight and tries again to save it. Reason: %2")
                               .arg(departureICAO, reason));
        }
    });

    // Forward live track updates to the map when no saved track is selected
    connect(m_recorder.get(), &FlightRecorder::trackGeoPathChanged, this, [this]() {
        if (m_displayedTrackUuid.isNull()) {
            emit displayedTrackPathChanged();
        }
    });
}


Flightlog::FlightLog::~FlightLog() = default;


void Flightlog::FlightLog::deferredInitialization()
{
    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::positionInfoChanged,
            this, &Flightlog::FlightLog::onPositionUpdated);

    connect(GlobalObject::globalSettings(), &GlobalSettings::autoFlightDetectionChanged,
            this, [this]() { onAutoFlightDetectionChanged(true); });

    // Forward GlobalSettings NOTIFY signals so FlightLog property bindings
    // stay consistent regardless of who writes the underlying setting.
    connect(GlobalObject::globalSettings(), &GlobalSettings::trackRecordingChanged,
            this, [this]() {
                emit trackRecordingChanged();
                emit displayedTrackPathChanged();
            });
    connect(GlobalObject::globalSettings(), &GlobalSettings::showCurrentFlightTraceChanged,
            this, [this]() {
                emit showCurrentFlightTraceChanged();
                emit displayedTrackPathChanged();
            });

    // What it takes to go on detecting flights while the app is in the
    // background
    m_background->initialize();
    connect(m_background.get(), &FlightLogBackground::backgroundLocationUnavailable,
            this, &FlightLog::backgroundLocationUnavailable);

    // Store flights that could not be saved at their landing
    m_session->loadUnsavedFlights();

    // Take up a flight that was in progress when the app ended
    m_session->resumeFlightInProgress();

    // If auto-detection was already enabled (persisted setting), start the service now.
    // Do not show a permission dialog here: main.qml requests location access at
    // startup, and Android ignores a second concurrent request.
    if (GlobalObject::globalSettings()->autoFlightDetection()) {
        onAutoFlightDetectionChanged(false);
    }
}


//
// Properties
//

auto Flightlog::FlightLog::displayedTrackUuid() const -> QString
{
    if (m_displayedTrackUuid.isNull()) {
        return {};
    }
    return m_displayedTrackUuid.toString(QUuid::WithoutBraces);
}


auto Flightlog::FlightLog::detectionState() const -> FlightDetector::DetectionState
{
    return m_session->detectionState();
}


//
// CRUD operations
//

bool Flightlog::FlightLog::addFlight(const Flightlog::Flight& flight)
{
    // The UUID is the key of a flight, in the list and in the database:
    // upsert() below would overwrite a stored flight with the same UUID, and
    // the list would show two entries until the next start. Changes to a
    // flight that is in the log go through updateFlight().
    if (m_model->row(flight.uuid()) >= 0) {
        return false;
    }
    return storeFlight(flight, nullptr);
}


auto Flightlog::FlightLog::findFlight(const QUuid& uuid) const -> std::optional<Flight>
{
    const auto row = m_model->row(uuid);
    if (row < 0) {
        return {};
    }
    return m_model->flights().at(row);
}


auto Flightlog::FlightLog::storeFlight(const Flight& flight, QString* error) -> bool
{
    const auto row = m_model->row(flight.uuid());
    auto f = flight;
    if (row < 0) {
        resolveCoordinates(f);
    }
    // Persist first: do not publish a flight, or a change, that would
    // silently vanish on the next start.
    if (!m_storage->upsert(f, error)) {
        return false;
    }
    if (row < 0) {
        m_model->add(f);
    } else {
        m_model->replace(row, f);
    }
    return true;
}

void Flightlog::FlightLog::setTrackRecording(bool enabled)
{
    auto* settings = GlobalObject::globalSettings();
    if (settings != nullptr) {
        settings->setTrackRecording(enabled);
    }
    // Signal forwarded via GlobalSettings::trackRecordingChanged connection
}

bool Flightlog::FlightLog::trackRecording() const
{
    auto* settings = GlobalObject::globalSettings();
    if (settings != nullptr) {
        return settings->trackRecording();
    }
    return true; // default
}

void Flightlog::FlightLog::setShowCurrentFlightTrace(bool enabled)
{
    auto* settings = GlobalObject::globalSettings();
    if (settings != nullptr) {
        settings->setShowCurrentFlightTrace(enabled);
    }
    // Signal forwarded via GlobalSettings::showCurrentFlightTraceChanged connection
}

bool Flightlog::FlightLog::showCurrentFlightTrace() const
{
    auto* settings = GlobalObject::globalSettings();
    if (settings != nullptr) {
        return settings->showCurrentFlightTrace();
    }
    return true; // default
}


bool Flightlog::FlightLog::removeFlight(const QString& uuid)
{
    return removeFlights({uuid});
}


bool Flightlog::FlightLog::removeFlights(const QStringList& uuids)
{
    // Collect the flights that actually exist
    QList<QUuid> removedIds;
    for (const QString& uuid : uuids) {
        const auto id = QUuid::fromString(uuid);
        if (id.isNull()) {
            continue;
        }
        if (m_model->row(id) >= 0) {
            removedIds.append(id);
        }
    }
    if (removedIds.isEmpty()) {
        return false;
    }

    // Persist first. If the database rows cannot be removed, keep the
    // flights and their track files: a leftover file is harmless, but a
    // database row pointing to a deleted file would resurrect a trackless
    // flight on the next start. removeMany() is transactional and has
    // already emitted saveError() on failure.
    if (!m_storage->removeMany(removedIds)) {
        return false;
    }

    for (const auto& id : removedIds) {
        // Look up the row again: it changes as flights are removed
        const auto row = m_model->row(id);
        if (row < 0) {
            continue;
        }
        // A copy: the side effects below must not change the model behind
        // its back
        auto flight = m_model->flights().at(row);

        // If this flight's track is currently displayed, hide it first
        if (flight.uuid() == m_displayedTrackUuid) {
            hideTrack();
        }

        // If this is the flight in progress, the session stops following
        // it. If the landing of the flight is still waiting to be saved, the
        // session gives it up.
        m_session->giveUpFlight(id);
        m_recorder->removeTrack(flight);
        m_model->remove(row);
    }
    return true;
}


bool Flightlog::FlightLog::clearFlights()
{
    // A copy, to remove the track files once the log is cleared
    auto flights = m_model->flights();
    if (flights.isEmpty()) {
        return false;
    }
    // Persist first; see removeFlights() for the rationale.
    if (!m_storage->removeAll()) {
        return false;
    }
    hideTrack();
    // The flight in progress and the flights that are waiting to be saved
    // go with the log, so that none of them comes back into the cleared log
    m_session->giveUpAllFlights();
    for (auto& flight : flights) {
        m_recorder->removeTrack(flight);
    }
    m_model->reset({});
    return true;
}



bool Flightlog::FlightLog::updateFlight(const QString& uuid, const Flightlog::Flight& flight)
{
    const auto row = m_model->row(QUuid::fromString(uuid));
    if (row < 0) {
        return false;
    }

    return storeFlight(applyEdits(m_model->flights().at(row), flight), nullptr);
}


// Parse a date entered by the user. Returns an invalid QDate unless the text
// is a valid calendar date in yyyy-MM-dd format.
static auto parseDate(const QString& text) -> QDate
{
    static const QRegularExpression pattern(u"^(\\d{4})-(\\d{2})-(\\d{2})$"_s);
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return {};
    }
    return QDate(match.captured(1).toInt(), match.captured(2).toInt(), match.captured(3).toInt());
}


// Parse a time entered by the user. Returns an invalid QTime unless the text
// is a valid time of day in HH:mm, H:mm, HHmm or Hmm format.
static auto parseTime(const QString& text) -> QTime
{
    static const QRegularExpression pattern(u"^(\\d{1,2}):?(\\d{2})$"_s);
    const auto match = pattern.match(text.trimmed());
    if (!match.hasMatch()) {
        return {};
    }
    return QTime(match.captured(1).toInt(), match.captured(2).toInt());
}


// Editors show and deliver times with a resolution of one minute. If the
// edited time is the original time cut to the full minute, then the user did
// not change it, and the original time is kept, seconds included.
static auto keepSeconds(const QDateTime& original, const QDateTime& edited) -> QDateTime
{
    if (!original.isValid() || !edited.isValid()) {
        return edited;
    }
    auto fullMinute = original.toUTC();
    fullMinute.setTime(QTime(fullMinute.time().hour(), fullMinute.time().minute()));
    return (fullMinute == edited) ? original : edited;
}


auto Flightlog::FlightLog::applyEdits(const Flightlog::Flight& original, const Flightlog::Flight& edited) -> Flightlog::Flight
{
    // Start from the original, so that the fields that cannot be edited
    // (identity, track file, coordinates) are kept by default.
    auto f = original;

    // Only clear a coordinate when its ICAO code actually changes, so
    // resolveCoordinates() below re-derives it from the new code. If the
    // code is unchanged, the coordinate is left exactly as it was — this is
    // what protects a real GPS-derived coordinate (from automatic detection
    // or the "End Flight" button) from being replaced by an ICAO-based
    // approximation just because some other field was edited.
    if (edited.departureICAO() != original.departureICAO()) {
        f.setDepartureCoordinate({});
    }
    if (edited.arrivalICAO() != original.arrivalICAO()) {
        f.setArrivalCoordinate({});
    }

    f.setDepartureICAO(edited.departureICAO());
    f.setArrivalICAO(edited.arrivalICAO());
    f.setOffBlockTime(keepSeconds(original.offBlockTime(), edited.offBlockTime()));
    f.setStartTime(keepSeconds(original.startTime(), edited.startTime()));
    f.setLandingTime(keepSeconds(original.landingTime(), edited.landingTime()));
    f.setOnBlockTime(keepSeconds(original.onBlockTime(), edited.onBlockTime()));
    f.setPilotName(edited.pilotName());
    f.setAircraftCallsign(edited.aircraftCallsign());
    f.setComments(edited.comments());
    f.setLandingCount(edited.landingCount());

    resolveCoordinates(f);
    return f;
}


auto Flightlog::FlightLog::createFlight(
    const QString& departureICAO,
    const QString& arrivalICAO,
    const QString& date,
    const QString& offBlockTimeStr,
    const QString& startTimeStr,
    const QString& landingTimeStr,
    const QString& onBlockTimeStr,
    const QString& pilotName,
    const QString& aircraftCallsign,
    const QString& comments) -> Flightlog::Flight
{
    Flight f;
    f.setDepartureICAO(departureICAO);
    f.setArrivalICAO(arrivalICAO);

    // The date is the date of the start time. Place the other times around
    // the start time, so that a flight can pass midnight UTC.
    const auto startTime = parseDateTime(date, startTimeStr);
    auto offBlockTime = parseDateTime(date, offBlockTimeStr);
    auto landingTime = parseDateTime(date, landingTimeStr);
    auto onBlockTime = parseDateTime(date, onBlockTimeStr);
    if (startTime.isValid()) {
        if (offBlockTime.isValid() && (offBlockTime > startTime)) {
            offBlockTime = offBlockTime.addDays(-1);
        }
        if (landingTime.isValid() && (landingTime < startTime)) {
            landingTime = landingTime.addDays(1);
        }
        // The landing time is less than a day after the start time, so that
        // this loop runs twice at most.
        const auto& arrivalTime = landingTime.isValid() ? landingTime : startTime;
        while (onBlockTime.isValid() && (onBlockTime < arrivalTime)) {
            onBlockTime = onBlockTime.addDays(1);
        }
    }
    f.setOffBlockTime(offBlockTime);
    f.setStartTime(startTime);
    f.setLandingTime(landingTime);
    f.setOnBlockTime(onBlockTime);
    f.setPilotName(pilotName);
    f.setAircraftCallsign(aircraftCallsign);
    f.setComments(comments);
    f.setLandingCount(1);
    return f;
}


auto Flightlog::FlightLog::isValidDate(const QString& date) -> bool
{
    return parseDate(date).isValid();
}


auto Flightlog::FlightLog::isValidTime(const QString& time) -> bool
{
    return parseTime(time).isValid();
}


auto Flightlog::FlightLog::normalizedTime(const QString& time) -> QString
{
    const auto parsed = parseTime(time);
    if (!parsed.isValid()) {
        return time;
    }
    return parsed.toString(u"HH:mm"_s);
}


void Flightlog::FlightLog::endFlight()
{
    // The flight ends now, at the current position. Without a current
    // position, the flight gets no arrival coordinate.
    QGeoCoordinate position;
    auto* positionProvider = GlobalObject::positionProvider();
    if (positionProvider != nullptr) {
        const auto info = positionProvider->positionInfo();
        if (info.isValid()) {
            position = info.coordinate();
        }
    }
    m_session->endFlight(QDateTime::currentDateTimeUtc(), position);
}


auto Flightlog::FlightLog::lastArrivalICAO(const QString& aircraftCallsign) const -> QString
{
    for (const auto& flight : m_model->flights()) {
        if (flight.aircraftCallsign().compare(aircraftCallsign, Qt::CaseInsensitive) == 0 && !flight.arrivalICAO().isEmpty()) {
            return flight.arrivalICAO();
        }
    }
    return {};
}


auto Flightlog::FlightLog::nearestAirfield(const QGeoCoordinate& position, double proximityM) -> GeoMaps::Waypoint
{
    auto coord = position;
    if (!coord.isValid()) {
        // Use the current position only. The last valid coordinate is stored
        // across restarts and defaults to EDTF, so it can be far away from
        // where the user is now.
        auto* positionProvider = GlobalObject::positionProvider();
        if (positionProvider == nullptr) {
            return {};
        }
        const auto info = positionProvider->positionInfo();
        if (!info.isValid()) {
            return {};
        }
        coord = info.coordinate();
        if (!coord.isValid()) {
            return {};
        }
    }

    auto* geoMapProvider = GlobalObject::geoMapProvider();
    if (geoMapProvider == nullptr) {
        return {};
    }

    auto nearby = geoMapProvider->nearbyWaypoints(coord, u"AD"_s);
    if (nearby.isEmpty()) {
        return {};
    }

    auto closest = nearby.first();
    if (coord.distanceTo(closest.coordinate()) > proximityM) {
        return {};
    }

    return closest;
}


auto Flightlog::FlightLog::currentAirfield() const -> GeoMaps::Waypoint
{
    if (m_session->detectionState() != FlightDetector::Idle) {
        return {};
    }
    auto* positionProvider = GlobalObject::positionProvider();
    if (positionProvider == nullptr) {
        return {};
    }
    const auto groundSpeed = positionProvider->positionInfo().groundSpeed();
    if (groundSpeed.isFinite() && groundSpeed >= takeoffSpeed()) {
        return {};
    }
    return nearestAirfield();
}


auto Flightlog::FlightLog::takeoffSpeed() -> Units::Speed
{
    const auto minSpeed = GlobalObject::navigator()->aircraft().minimumSpeed();
    if (minSpeed.isFinite()) {
        return minSpeed;
    }
    return Units::Speed::fromKMH(defaultTakeoffSpeedKMH);
}


auto Flightlog::FlightLog::exportToIGC(const QString& uuid) const -> QByteArray
{
    auto targetUuid = QUuid::fromString(uuid);
    const auto& flights = m_model->flights();
    auto it = std::ranges::find_if(flights, [&](const Flight& f) {
        return f.uuid() == targetUuid;
    });
    if (it == flights.end()) {
        return {};
    }
    return m_recorder->exportToIGC(*it);
}


auto Flightlog::FlightLog::flightsForUuids(const QStringList& uuids) const -> QList<Flight>
{
    const auto& allFlights = m_model->flights();
    if (uuids.isEmpty()) {
        return allFlights;
    }
    QSet<QUuid> ids;
    ids.reserve(uuids.size());
    for (const QString& uuid : uuids) {
        ids.insert(QUuid::fromString(uuid));
    }

    // Walk the log rather than the list, so that the result is in log order
    // and not in the order in which the user selected the flights
    QList<Flight> result;
    for (const auto& flight : allFlights) {
        if (ids.contains(flight.uuid())) {
            result.append(flight);
        }
    }
    return result;
}


auto Flightlog::FlightLog::exportToForeFlight(const QStringList& uuids) const -> QByteArray
{
    return FlightLogExportForeFlight::toCSV(flightsForUuids(uuids));
}


auto Flightlog::FlightLog::exportToJSON(const QStringList& uuids) const -> QByteArray
{
    // The export is for the exchange of flight entries. The GPS tracks are
    // not part of it, so do not name files that the receiver does not have.
    auto flights = flightsForUuids(uuids);
    for (auto& flight : flights) {
        flight.setTrackFile({});
    }
    return FlightLogExportJSON::toJSON(flights);
}


auto Flightlog::FlightLog::importFromJSON(const QString& fileName) -> QString
{
    auto file = FileFormats::DataFileAbstract::openFileURL(fileName);
    if (!file->open(QIODevice::ReadOnly)) {
        return tr("Cannot open file: %1").arg(file->errorString());
    }
    const auto raw = file->readAll();
    file->close();

    auto result = FlightLogExportJSON::ReadResult::Ok;
    const auto imported = FlightLogExportJSON::fromJSON(raw, &result);
    switch (result) {
    case FlightLogExportJSON::ReadResult::Ok:
        // A flight log without flights is in order. Nothing is imported.
        break;
    case FlightLogExportJSON::ReadResult::NotAFlightLog:
        return tr("The file does not contain a valid flight log.");
    case FlightLogExportJSON::ReadResult::NewerVersion:
        return tr("The file was written by a newer version of this app and cannot be imported with this version.");
    }

    const auto& flights = m_model->flights();
    QSet<QUuid> existingUuids;
    existingUuids.reserve(flights.size());
    for (const auto& f : flights) {
        existingUuids.insert(f.uuid());
    }

    QList<Flight> newFlights;
    for (const auto& importedFlight : imported) {
        if (existingUuids.contains(importedFlight.uuid())) {
            continue;
        }
        auto flight = importedFlight;
        // The JSON export format never includes the actual IGC track data,
        // only metadata. A file exported by an earlier version of this app
        // still names the track file of the exporting device, which does
        // not exist here.
        flight.setTrackFile({});
        resolveCoordinates(flight);
        existingUuids.insert(flight.uuid());
        newFlights.append(flight);
    }

    if (newFlights.isEmpty()) {
        return {};
    }

    if (!m_storage->upsertMany(newFlights)) {
        // upsertMany() has already emitted saveError() with the details;
        // returning a non-empty string here suppresses the "N flight(s)
        // imported" success toast so the UI does not report success for an
        // import that was not actually persisted.
        return tr("Failed to save the imported flights to storage. Nothing was imported.");
    }

    for (const auto& flight : std::as_const(newFlights)) {
        m_model->add(flight);
    }
    return {};
}


auto Flightlog::FlightLog::importedFlightsMessage(qsizetype count) -> QString
{
    if (count <= 0) {
        return tr("No new flights to import — already in the log");
    }
    //: Toast after a flight log import. %1 is the number of imported
    //: flights. Label form, so that the words do not depend on the number.
    return tr("Flights imported: %1").arg(count);
}


bool Flightlog::FlightLog::removeTrack(const QString& uuid)
{
    const auto row = m_model->row(QUuid::fromString(uuid));
    if (row < 0) {
        return false;
    }

    auto flight = m_model->flights().at(row);
    if (flight.trackFile().isEmpty()) {
        return false;
    }

    // The recorder is writing the track file of the flight in progress
    if (flight.uuid() == m_session->flightInProgress()) {
        return false;
    }

    // Persist the flight without its track reference first. Only then delete
    // the file, so a database failure cannot leave a row pointing to a
    // missing file. upsert() has already emitted saveError() on failure.
    auto updatedFlight = flight;
    updatedFlight.setTrackFile({});
    if (!m_storage->upsert(updatedFlight)) {
        return false;
    }

    // If this track is currently displayed, hide it first
    if (flight.uuid() == m_displayedTrackUuid) {
        hideTrack();
    }

    // Deletes the file and clears the track reference of the flight
    m_recorder->removeTrack(flight);
    m_model->replace(row, flight);
    return true;
}


auto Flightlog::FlightLog::displayedTrackPath() const -> QGeoPath
{
    // If a saved track is selected, return its cached path
    if (!m_displayedTrackUuid.isNull()) {
        return m_displayedTrackPath;
    }

    // Otherwise return the live recording track when enabled. While
    // recording is off, the recorder keeps the track recorded so far, but it
    // is not shown: it is saved at landing only if recording is on again.
    if (!trackRecording() || !showCurrentFlightTrace()) {
        return {};
    }

    // The live trace is shown once the takeoff is confirmed. The recorder
    // has points during the takeoff phase as well, but most takeoff phases
    // end without a takeoff: a fast taxi, or a car near an airfield. Their
    // trace would appear on the map and vanish again.
    const auto state = detectionState();
    if ((state != FlightDetector::InFlight) && (state != FlightDetector::LandingPhase)) {
        return {};
    }

    // Live recording track (empty if not recording)
    return m_recorder->trackGeoPath();
}


bool Flightlog::FlightLog::showTrack(const QString& uuid)
{
    auto targetUuid = QUuid::fromString(uuid);
    const auto& flights = m_model->flights();
    auto it = std::ranges::find_if(flights, [&](const Flight& f) {
        return f.uuid() == targetUuid;
    });
    if (it == flights.end()) {
        return false;
    }
    if (!it->hasTrack()) {
        return false;
    }

    // Load into a local first — only commit state if successful
    auto path = m_recorder->loadTrackPath(*it);
    if (path.isEmpty()) {
        return false;
    }
    setDisplayedTrack(it->uuid(), QGeoPath(path));
    return true;
}


void Flightlog::FlightLog::hideTrack()
{
    setDisplayedTrack({}, {});
}


void Flightlog::FlightLog::setDisplayedTrack(const QUuid& uuid, const QGeoPath& path)
{
    const bool uuidChanged = (uuid != m_displayedTrackUuid);
    m_displayedTrackUuid = uuid;
    m_displayedTrackPath = uuid.isNull() ? QGeoPath {} : path;
    emit displayedTrackPathChanged();
    if (uuidChanged) {
        emit displayedTrackUuidChanged();
    }
}


//
// Coordinate resolution
//

void Flightlog::FlightLog::resolveCoordinates(Flight& flight)
{
    auto* geoMapProvider = GlobalObject::geoMapProvider();
    if (geoMapProvider == nullptr) {
        return;
    }

    // Only fill in a coordinate that isn't already set. A coordinate can
    // already be present here because it came from a real GPS fix (automatic
    // flight detection, or the "End Flight" button) rather than an ICAO
    // lookup — that is strictly more trustworthy than an airport's charted
    // position and must not be overwritten.
    if (!flight.departureCoordinate().isValid() && !flight.departureICAO().isEmpty()) {
        auto wp = geoMapProvider->findByID(flight.departureICAO());
        if (wp.coordinate().isValid()) {
            flight.setDepartureCoordinate(wp.coordinate());
        }
    }

    if (!flight.arrivalCoordinate().isValid() && !flight.arrivalICAO().isEmpty()) {
        auto wp = geoMapProvider->findByID(flight.arrivalICAO());
        if (wp.coordinate().isValid()) {
            flight.setArrivalCoordinate(wp.coordinate());
        }
    }
}


//
// Persistence
//

void Flightlog::FlightLog::load()
{
    m_model->reset(m_storage->loadAll());
}


auto Flightlog::FlightLog::parseDateTime(const QString& date, const QString& timeStr) -> QDateTime
{
    const auto parsedDate = parseDate(date);
    const auto parsedTime = parseTime(timeStr);
    if (!parsedDate.isValid() || !parsedTime.isValid()) {
        return {};
    }
    return QDateTime(parsedDate, parsedTime, QTimeZone::UTC);
}


//
// What the session needs from the app, see FlightSession::Host. The methods
// findFlight() and storeFlight() are with the CRUD operations above.
//

auto Flightlog::FlightLog::lookupAirfield(const QGeoCoordinate& position) -> std::optional<FlightDetector::Airfield>
{
    const auto airfield = nearestAirfield(position, std::numeric_limits<double>::infinity());
    if (!airfield.isValid()) {
        return {};
    }
    return FlightDetector::Airfield {airfield.shortName(), airfield.coordinate()};
}


auto Flightlog::FlightLog::detectionEnabled() const -> bool
{
    return GlobalObject::globalSettings()->autoFlightDetection();
}


auto Flightlog::FlightLog::trackRecordingEnabled() const -> bool
{
    return trackRecording();
}


auto Flightlog::FlightLog::aircraftName() const -> QString
{
    return GlobalObject::navigator()->aircraft().name();
}


auto Flightlog::FlightLog::currentTime() const -> QDateTime
{
    return QDateTime::currentDateTimeUtc();
}


//
// What the session reports
//

void Flightlog::FlightLog::onDetectionStateChanged()
{
    const auto state = m_session->detectionState();
    if ((state == FlightDetector::InFlight) && !m_displayedTrackUuid.isNull()) {
        // From the takeoff on, the map shows the live trace instead of a
        // saved track
        hideTrack();
    } else if (m_displayedTrackUuid.isNull()) {
        // The live trace depends on the state, see displayedTrackPath()
        emit displayedTrackPathChanged();
    }
    m_background->setDetectorIdle(state == FlightDetector::Idle);
    emit detectionStateChanged();
}


void Flightlog::FlightLog::onTakeoffDetected(const QString& departureICAO, const QDateTime& startTime)
{
    const auto timeStr = startTime.toUTC().time().toString(u"HH:mm"_s);

    // Tell the pilot, also if the app is in the background
    m_background->notifyTakeoff(departureICAO, timeStr);

    emit takeoffDetected(timeStr);
}


void Flightlog::FlightLog::onFlightCompleted(const QUuid& uuid, const QString& trackFile, const QGeoPath& trackPath)
{
    // Keep on the map what the pilot has seen there during the flight: if
    // the live trace was shown, show the saved track from now on. If the
    // live trace was not shown, do not make a line appear at the landing;
    // the pilot can show the track from the flight log page. Show the track
    // only if the list has the flight with this track file, so that the
    // track on the map belongs to an entry from which the pilot can hide it.
    const auto row = m_model->row(uuid);
    if (showCurrentFlightTrace()
        && !trackPath.path().isEmpty()
        && (row >= 0)
        && (m_model->flights().at(row).trackFile() == trackFile)) {
        setDisplayedTrack(uuid, trackPath);
    } else {
        emit displayedTrackPathChanged();
    }
}


void Flightlog::FlightLog::onLandingDetected(const QString& arrivalICAO, const QDateTime& landingTime)
{
    const auto timeStr = landingTime.toUTC().time().toString(u"HH:mm"_s);

    emit landingDetected(timeStr);

    // Tell the pilot, also if the app is in the background
    m_background->notifyLanding(arrivalICAO, timeStr);
}


//
// Position updates and settings
//

void Flightlog::FlightLog::onPositionUpdated()
{
    const auto info = GlobalObject::positionProvider()->positionInfo();
    if (!GlobalObject::globalSettings()->autoFlightDetection() || !info.isValid()) {
        // There is no fix to hand over: detection is off, or there is no
        // position, or the position is too old. The session is called all
        // the same: if detection is off, it resets a detector that is not
        // idle.
        m_session->processFix({});
        return;
    }

    // The session does not see the position provider, see FlightSession.
    // Hand it the fix, and the minimum speed of the current aircraft.
    m_session->processFix({.timestamp = info.timestamp(),
                           .coordinate = info.coordinate(),
                           .groundSpeed = info.groundSpeed(),
                           .altitudeAMSL = info.trueAltitudeAMSL(),
                           .altitudeAGL = info.trueAltitudeAGL(),
                           .minimumSpeed = GlobalObject::navigator()->aircraft().minimumSpeed()},
                          GlobalObject::positionProvider()->pressureAltitude());
}


// userInitiated is only used on Android, see FlightLogBackground.
void Flightlog::FlightLog::onAutoFlightDetectionChanged(bool userInitiated)
{
    // First, what the platform needs for detection in the background. On
    // iOS, background location updates are set up before positioning starts.
    m_background->onAutoFlightDetectionChanged(userInitiated);

    // Ensure the satellite GPS source is running whenever auto-detection is
    // enabled. QML calls startUpdates() on Component.onCompleted, but if the
    // process was killed and restarted by the Android foreground service
    // (START_STICKY) the QML engine may not re-execute that handler.
    // Calling startUpdates() here guarantees GPS flows into the detector
    // regardless of whether the UI is visible.
    if (GlobalObject::globalSettings()->autoFlightDetection()) {
        GlobalObject::positionProvider()->startUpdates();
        return;
    }

    // Detection was just disabled. The session resets the detector. If a
    // flight was in progress, it discards the track recorded so far and
    // stops following the flight.
    const bool flightWasInProgress = !m_session->flightInProgress().isNull();
    m_session->stopDetection();
    if (flightWasInProgress && m_displayedTrackUuid.isNull()) {
        // Was showing the live trace — tell the map it's gone
        emit displayedTrackPathChanged();
    }
}
