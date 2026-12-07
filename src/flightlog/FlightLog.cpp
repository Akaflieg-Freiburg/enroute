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
#include <QFile>
#include <QGeoPath>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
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
#include "navigation/Navigator.h"
#include "positioning/PositionProvider.h"

using namespace Qt::Literals::StringLiterals;



//
// Constructors and destructors
//

Flightlog::FlightLog::FlightLog(QObject *parent)
    : GlobalObject(parent)
    , m_model(new FlightLogModel(this))
    , m_detector(new FlightDetector(&FlightLog::lookupAirfield, this))
    , m_recorder(std::make_unique<FlightRecorder>(this))
    , m_storage(std::make_unique<FlightLogStorage>(this))
    , m_background(std::make_unique<FlightLogBackground>(this))
{
    connect(m_storage.get(), &FlightLogStorage::saveError, this, &FlightLog::saveError);

    // Every change of the model is a change of the flight log
    connect(m_model, &QAbstractItemModel::rowsInserted, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::dataChanged, this, &FlightLog::flightsChanged);
    connect(m_model, &QAbstractItemModel::modelReset, this, &FlightLog::flightsChanged);

    load();

    // Takeoff and landing, as the detector finds them
    connect(m_detector, &FlightDetector::detectionStateChanged, this, &FlightLog::onDetectionStateChanged);
    connect(m_detector, &FlightDetector::takeoffDetected, this, &FlightLog::onTakeoffDetected);
    connect(m_detector, &FlightDetector::landingDetected, this, &FlightLog::onLandingDetected);

    // The recorder writes the track of the flight in progress to its file as
    // it is recorded. Note the file in the flight as soon as it exists.
    connect(m_recorder.get(), &FlightRecorder::trackFileStarted, this, &FlightLog::onTrackFileStarted);

    // Keep the note of the flight in progress up to date
    m_flightInProgressTimer.setInterval(60 * 1000); // once a minute
    connect(&m_flightInProgressTimer, &QTimer::timeout, this, &FlightLog::saveFlightInProgress);

    // Try again to store flights that could not be saved at their landing
    m_unsavedFlightsTimer.setInterval(60 * 1000); // once a minute
    connect(&m_unsavedFlightsTimer, &QTimer::timeout, this, &FlightLog::storeUnsavedFlights);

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
    loadUnsavedFlights();

    // Take up a flight that was in progress when the app ended
    resumeFlightInProgress();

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
    return m_detector->detectionState();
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

    auto f = flight;
    resolveCoordinates(f);
    // Persist first. upsert() emits saveError() on failure; do not publish a
    // flight that would silently vanish on the next start.
    if (!m_storage->upsert(f)) {
        return false;
    }
    m_model->add(f);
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
    const auto id = QUuid::fromString(uuid);
    if (id.isNull()) {
        return false;
    }
    const auto row = m_model->row(id);
    if (row < 0) {
        return false;
    }

    // A copy: the side effects below must not change the model behind its back
    auto flight = m_model->flights().at(row);

    // Persist first. If the database row cannot be removed, keep the flight
    // and its track file: a leftover file is harmless, but a database row
    // pointing to a deleted file would resurrect a trackless flight on the
    // next start. remove() has already emitted saveError().
    if (!m_storage->remove(id)) {
        return false;
    }

    // If this flight's track is currently displayed, hide it first
    if (flight.uuid() == m_displayedTrackUuid) {
        hideTrack();
    }

    // If the landing of the flight is still waiting to be saved, give it up
    dropUnsavedFlight(id);

    // If the in-progress flight is being removed, reset tracking
    if (flight.uuid() == m_currentFlightUuid) {
        forgetFlightInProgress();
        if (m_detector->detectionState() != FlightDetector::Idle) {
            m_detector->resetDetection();
        }
        m_recorder->clearTrack();
    }

    m_recorder->removeTrack(flight);
    m_model->remove(row);
    return true;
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

    // Persist first; see removeFlight() for the rationale. removeMany() is
    // transactional and has already emitted saveError() on failure.
    if (!m_storage->removeMany(removedIds)) {
        return false;
    }

    for (const auto& id : removedIds) {
        // Look up the row again: it changes as flights are removed
        const auto row = m_model->row(id);
        if (row < 0) {
            continue;
        }
        auto flight = m_model->flights().at(row);
        if (flight.uuid() == m_displayedTrackUuid) {
            hideTrack();
        }
        dropUnsavedFlight(id);
        if (flight.uuid() == m_currentFlightUuid) {
            forgetFlightInProgress();
            if (m_detector->detectionState() != FlightDetector::Idle) {
                m_detector->resetDetection();
            }
            m_recorder->clearTrack();
        }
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
    // Persist first; see removeFlight() for the rationale.
    if (!m_storage->removeAll()) {
        return false;
    }
    hideTrack();
    if (m_detector->detectionState() != FlightDetector::Idle) {
        m_detector->resetDetection();
    }
    if (!m_currentFlightUuid.isNull()) {
        forgetFlightInProgress();
        m_recorder->clearTrack();
    }
    for (auto& flight : flights) {
        m_recorder->removeTrack(flight);
    }
    // Flights that are waiting to be saved go with the log, so that none of
    // them comes back into the cleared log
    for (auto& flight : m_unsavedFlights) {
        m_recorder->removeTrack(flight);
    }
    m_unsavedFlights.clear();
    writeUnsavedFlights();
    m_unsavedFlightsTimer.stop();
    m_model->reset({});
    return true;
}



bool Flightlog::FlightLog::updateFlight(const QString& uuid, const Flightlog::Flight& flight)
{
    const auto row = m_model->row(QUuid::fromString(uuid));
    if (row < 0) {
        return false;
    }

    const auto f = applyEdits(m_model->flights().at(row), flight);

    // Persist first; see addFlight() for the rationale.
    if (!m_storage->upsert(f)) {
        return false;
    }
    m_model->replace(row, f);
    return true;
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
    m_detector->endFlight(QDateTime::currentDateTimeUtc(), position);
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
    if (m_detector->detectionState() != FlightDetector::Idle) {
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
    if (flight.uuid() == m_currentFlightUuid) {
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
// Detector signal handlers
//

auto Flightlog::FlightLog::lookupAirfield(const QGeoCoordinate& position) -> std::optional<FlightDetector::Airfield>
{
    const auto airfield = nearestAirfield(position, std::numeric_limits<double>::infinity());
    if (!airfield.isValid()) {
        return {};
    }
    return FlightDetector::Airfield {airfield.shortName(), airfield.coordinate()};
}


void Flightlog::FlightLog::onDetectionStateChanged()
{
    const auto state = m_detector->detectionState();
    if (state == FlightDetector::Idle) {
        // An idle detector means that there is no live track. A takeoff
        // phase that ends without a takeoff leaves points in the recorder;
        // discard them. At a landing, onLandingDetected() has run before and
        // has saved and cleared the track already.
        m_recorder->clearTrack();
    }
    if ((state == FlightDetector::InFlight) && !m_displayedTrackUuid.isNull()) {
        // From the takeoff on, the map shows the live trace instead of a
        // saved track
        hideTrack();
    } else if (m_displayedTrackUuid.isNull()) {
        // The live trace depends on the state, see displayedTrackPath()
        emit displayedTrackPathChanged();
    }
    // A touch-and-go changes the landing count of the flight in progress
    saveFlightInProgress();
    emit detectionStateChanged();
}


void Flightlog::FlightLog::saveFlightInProgress()
{
    if (m_currentFlightUuid.isNull()) {
        return;
    }
    const auto state = m_detector->detectionState();
    if ((state != FlightDetector::InFlight) && (state != FlightDetector::LandingPhase)) {
        return;
    }

    QJsonObject json;
    json[u"uuid"_s] = m_currentFlightUuid.toString(QUuid::WithoutBraces);
    json[u"landingCount"_s] = m_detector->landingCount();
    json[u"lastSeen"_s] = QDateTime::currentDateTimeUtc().toString(Qt::ISODate);

    // If the file cannot be written, the flight is not resumed after the app
    // has ended. The flight log itself is not affected.
    QSaveFile file(m_flightInProgressFile);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(QJsonDocument(json).toJson(QJsonDocument::Compact));
    file.commit();
}


void Flightlog::FlightLog::forgetFlightInProgress()
{
    m_currentFlightUuid = {};
    m_flightInProgressTimer.stop();
    QFile::remove(m_flightInProgressFile);
}


void Flightlog::FlightLog::resumeFlightInProgress()
{
    QFile file(m_flightInProgressFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    file.close();

    // The file has served its purpose. A resumed flight writes it anew.
    QFile::remove(m_flightInProgressFile);

    const auto uuid = QUuid::fromString(json[u"uuid"_s].toString());
    const auto lastSeen = QDateTime::fromString(json[u"lastSeen"_s].toString(), Qt::ISODate);
    const auto landingCount = json[u"landingCount"_s].toInt();
    if (uuid.isNull() || !lastSeen.isValid()) {
        return;
    }

    // Do not resume a flight that the app has not seen for long: the aircraft
    // may have landed long ago, and the detector would log the landing now.
    // The flight then stays in the log without landing time, for the pilot to
    // complete.
    const auto age = lastSeen.secsTo(QDateTime::currentDateTimeUtc());
    if ((age < 0) || (age > resumeWindowS)) {
        return;
    }
    if (!GlobalObject::globalSettings()->autoFlightDetection()) {
        return;
    }
    const auto row = m_model->row(uuid);
    if (row < 0) {
        return;
    }
    const auto flight = m_model->flights().at(row);
    if (!flight.startTime().isValid() || flight.landingTime().isValid()) {
        return;
    }

    m_currentFlightUuid = uuid;
    m_takeoffFlight = flight;
    m_recorder->resumeFlight(flight);
    // Emits detectionStateChanged(), which writes the file
    m_detector->resumeFlight(flight.startTime(), landingCount);
    m_flightInProgressTimer.start();
}


void Flightlog::FlightLog::keepUnsavedFlight(const Flight& flight)
{
    dropUnsavedFlight(flight.uuid());
    m_unsavedFlights.append(flight);
    writeUnsavedFlights();
    m_unsavedFlightsTimer.start();
}


void Flightlog::FlightLog::dropUnsavedFlight(const QUuid& uuid)
{
    const auto removed = m_unsavedFlights.removeIf([&uuid](const Flight& flight) {
        return flight.uuid() == uuid;
    });
    if (removed == 0) {
        return;
    }
    writeUnsavedFlights();
    if (m_unsavedFlights.isEmpty()) {
        m_unsavedFlightsTimer.stop();
    }
}


void Flightlog::FlightLog::writeUnsavedFlights()
{
    if (m_unsavedFlights.isEmpty()) {
        QFile::remove(m_unsavedFlightsFile);
        return;
    }

    // If the file cannot be written, the flights are kept only as long as
    // the app runs.
    QSaveFile file(m_unsavedFlightsFile);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(FlightLogExportJSON::toJSON(m_unsavedFlights));
    file.commit();
}


void Flightlog::FlightLog::loadUnsavedFlights()
{
    QFile file(m_unsavedFlightsFile);
    if (!file.open(QIODevice::ReadOnly)) {
        return;
    }
    m_unsavedFlights = FlightLogExportJSON::fromJSON(file.readAll());
    file.close();
    if (m_unsavedFlights.isEmpty()) {
        // Nothing in the file that can be used
        QFile::remove(m_unsavedFlightsFile);
        return;
    }

    storeUnsavedFlights();
    if (!m_unsavedFlights.isEmpty()) {
        m_unsavedFlightsTimer.start();
    }
}


void Flightlog::FlightLog::storeUnsavedFlights()
{
    QList<Flight> remaining;
    for (const auto& unsaved : std::as_const(m_unsavedFlights)) {
        // The reason of a failure is not reported: the pilot has been told
        // at the landing that the flight is kept and tried again.
        QString error;

        const auto row = m_model->row(unsaved.uuid());
        if (row < 0) {
            // The flight could not be saved at takeoff either
            auto flight = unsaved;
            resolveCoordinates(flight);
            if (m_storage->upsert(flight, &error)) {
                m_model->add(flight);
            } else {
                remaining.append(unsaved);
            }
            continue;
        }

        // The flight is in the list as saved at takeoff. The pilot may have
        // edited the entry since.
        auto flight = m_model->flights().at(row);
        if (flight.landingTime().isValid()) {
            continue;
        }
        if (!unsaved.arrivalICAO().isEmpty()) {
            flight.setArrivalICAO(unsaved.arrivalICAO());
        }
        if (unsaved.arrivalCoordinate().isValid()) {
            flight.setArrivalCoordinate(unsaved.arrivalCoordinate());
        }
        flight.setLandingTime(unsaved.landingTime());
        flight.setLandingCount(unsaved.landingCount());
        // The entry may lack the track file, if the file could not be noted
        // at takeoff. It may also name a file that is gone: the track is
        // deleted at the landing if recording was switched off during the
        // flight, and the pilot may have removed it since.
        flight.setTrackFile(m_recorder->trackFileExists(unsaved) ? unsaved.trackFile() : QString {});
        if (m_storage->upsert(flight, &error)) {
            // The start time is unchanged, so the flight keeps its row
            m_model->replace(row, flight);
        } else {
            remaining.append(unsaved);
        }
    }

    if (remaining.size() != m_unsavedFlights.size()) {
        m_unsavedFlights = remaining;
        writeUnsavedFlights();
    }
    if (m_unsavedFlights.isEmpty()) {
        m_unsavedFlightsTimer.stop();
    }
}


void Flightlog::FlightLog::onTakeoffDetected(const QString& departureICAO,
                                              const QGeoCoordinate& departureCoordinate,
                                              const QDateTime& startTime)
{
    auto timeStr = startTime.toUTC().time().toString(u"HH:mm"_s);
    Flight flight;
    flight.setDepartureICAO(departureICAO);
    flight.setDepartureCoordinate(departureCoordinate);
    flight.setStartTime(startTime);
    flight.setAircraftCallsign(GlobalObject::navigator()->aircraft().name());

    // Add the preliminary flight entry so it appears in the list immediately.
    // If it cannot be saved, addFlight() has emitted saveError(). The flight
    // is then kept in m_takeoffFlight, and onLandingDetected() tries again.
    addFlight(flight);

    // Track which flight is in progress by its stable UUID
    m_currentFlightUuid = flight.uuid();
    m_takeoffFlight = flight;

    // From now on, the recorder writes the track to its file as it is
    // recorded. It reports the file through onTrackFileStarted().
    m_recorder->beginFlight(flight);

    // Note that a flight is in progress, see resumeFlightInProgress()
    saveFlightInProgress();
    m_flightInProgressTimer.start();

    // Tell the pilot, also if the app is in the background
    m_background->notifyTakeoff(departureICAO, timeStr);

    emit takeoffDetected(timeStr);
}


void Flightlog::FlightLog::onTrackFileStarted(const QString& trackFile)
{
    if (m_currentFlightUuid.isNull()) {
        return;
    }
    if (m_takeoffFlight.uuid() == m_currentFlightUuid) {
        m_takeoffFlight.setTrackFile(trackFile);
    }

    // The flight is not in the list if it could not be saved at takeoff
    const auto row = m_model->row(m_currentFlightUuid);
    if (row < 0) {
        return;
    }
    auto flight = m_model->flights().at(row);
    flight.setTrackFile(trackFile);
    // Persist first, see addFlight(). On failure, saveError() has been
    // emitted. The landing sets the track file again.
    if (m_storage->upsert(flight)) {
        m_model->replace(row, flight);
    }
}


void Flightlog::FlightLog::onLandingDetected(const QString& arrivalICAO,
                                                const QGeoCoordinate& arrivalCoordinate,
                                                const QDateTime& landingTime,
                                                int landingCount)
{
    auto timeStr = landingTime.toUTC().time().toString(u"HH:mm"_s);
    // Complete the in-progress flight by UUID lookup. It is not in the list
    // if it could not be saved at takeoff; then complete the flight as
    // created at takeoff, and try to add it now.
    const auto row = m_model->row(m_currentFlightUuid);
    const bool savedAtTakeoff = row >= 0;
    if (savedAtTakeoff
        || (!m_currentFlightUuid.isNull() && m_takeoffFlight.uuid() == m_currentFlightUuid)) {
        auto flight = savedAtTakeoff ? m_model->flights().at(row) : m_takeoffFlight;
        if (!arrivalICAO.isEmpty()) {
            flight.setArrivalICAO(arrivalICAO);
        }
        if (arrivalCoordinate.isValid()) {
            flight.setArrivalCoordinate(arrivalCoordinate);
        }
        flight.setLandingTime(landingTime);
        flight.setLandingCount(landingCount);

        // Complete the track file of the recorder, then always clear the
        // recorder — even when recording was off — so no stale points
        // linger in RAM or remain visible on the map.
        QGeoPath trackPath;
        if (trackRecording()) {
            if (m_recorder->saveTrack(flight)) {
                // Cache the geo path before the recorder is cleared
                trackPath = m_recorder->trackGeoPath();
            } else {
                emit saveError(tr("The GPS track of the flight from %1 could not be saved. The flight is in the log without a track.").arg(flight.departureICAO()));
            }
        }
        m_recorder->clearTrack();
        if (!trackRecording()) {
            // Recording was switched off during the flight. The track is not
            // kept then; delete what has been written of it.
            m_recorder->removeTrack(flight);
        }

        // Persist first, see addFlight(). If the flight cannot be saved, the
        // list is unchanged. The flight is then kept, with its track file,
        // and storeUnsavedFlights() tries again.
        QString error;
        if (!savedAtTakeoff) {
            resolveCoordinates(flight);
        }
        if (m_storage->upsert(flight, &error)) {
            if (savedAtTakeoff) {
                // The start time is unchanged, so the flight keeps its row
                m_model->replace(row, flight);
            } else {
                m_model->add(flight);
            }
        } else {
            keepUnsavedFlight(flight);
            if (flight.departureICAO().isEmpty()) {
                emit saveError(tr("The flight could not be saved in the flight log. "
                                  "The app keeps the flight and tries again to save it. Reason: %1")
                                   .arg(error));
            } else {
                emit saveError(tr("The flight from %1 could not be saved in the flight log. "
                                  "The app keeps the flight and tries again to save it. Reason: %2")
                                   .arg(flight.departureICAO(), error));
            }
        }

        // Keep on the map what the pilot has seen there during the flight:
        // if the live trace was shown, show the saved track from now on. If
        // the live trace was not shown, do not make a line appear at the
        // landing; the pilot can show the track from the flight log page.
        // Show the track only if the list has the flight with this track
        // file, so that the track on the map belongs to an entry from which
        // the pilot can hide it.
        const auto storedRow = m_model->row(flight.uuid());
        if (showCurrentFlightTrace()
            && !trackPath.path().isEmpty()
            && (storedRow >= 0)
            && (m_model->flights().at(storedRow).trackFile() == flight.trackFile())) {
            setDisplayedTrack(flight.uuid(), trackPath);
        } else {
            emit displayedTrackPathChanged();
        }
    }

    // Flight recording is complete
    forgetFlightInProgress();

    emit landingDetected(timeStr);

    // Tell the pilot, also if the app is in the background
    m_background->notifyLanding(arrivalICAO, timeStr);
}


//
// Position update delegation
//

void Flightlog::FlightLog::onPositionUpdated()
{
    // Only run auto-detection if the setting is enabled
    if (!GlobalObject::globalSettings()->autoFlightDetection()) {
        // If detection was in progress when disabled, reset state
        if (m_detector->detectionState() != FlightDetector::Idle) {
            m_detector->resetDetection();
        }
        return;
    }

    auto info = GlobalObject::positionProvider()->positionInfo();

    // Record the track while the detector is not idle: from the takeoff
    // phase on, so that the track includes the takeoff roll. The recorder
    // comes before the detector by choice, not by need. A fix is recorded
    // by the state that the detector was in before it saw the fix: the fix
    // that confirms a landing is in the track, the fix that starts a takeoff
    // phase is not. In the other order it would be the other way round.
    if (trackRecording() && (m_detector->detectionState() != FlightDetector::Idle)) {
        auto pressAlt = GlobalObject::positionProvider()->pressureAltitude();
        m_recorder->addFix(info, pressAlt);
    }

    // The detector does not see the position provider, see FlightDetector.
    // Hand it the fix, and the minimum speed of the current aircraft.
    if (!info.isValid()) {
        return;
    }
    m_detector->process({.timestamp = info.timestamp(),
                         .coordinate = info.coordinate(),
                         .groundSpeed = info.groundSpeed(),
                         .altitudeAMSL = info.trueAltitudeAMSL(),
                         .altitudeAGL = info.trueAltitudeAGL(),
                         .minimumSpeed = GlobalObject::navigator()->aircraft().minimumSpeed()});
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
    } else {
        // Detection was just disabled. Reset the detector's own state machine
        // so it doesn't stay stuck in InFlight/LandingPhase — otherwise a
        // later endFlight() call would still pass the detector's guard and
        // emit landingDetected for a flight m_currentFlightUuid (cleared
        // below) can no longer identify.
        if (m_detector->detectionState() != FlightDetector::Idle) {
            m_detector->resetDetection();
        }

        // If a flight was being recorded, discard the in-memory GPS track so
        // it doesn't appear frozen on the map or bleed into the next flight.
        // The flight entry itself (with its start time) is kept in the log —
        // the pilot can edit it manually.
        if (!m_currentFlightUuid.isNull()) {
            m_recorder->clearTrack();
            forgetFlightInProgress();
            if (m_displayedTrackUuid.isNull()) {
                // Was showing the live trace — tell the map it's gone
                emit displayedTrackPathChanged();
            }
        }
    }
}
