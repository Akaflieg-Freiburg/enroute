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

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include "flightlog/FlightLogExportJSON.h"
#include "flightlog/FlightRecorder.h"
#include "flightlog/FlightSession.h"

using namespace Qt::Literals::StringLiterals;


Flightlog::FlightSession::FlightSession(Host* host,
                                        FlightRecorder* recorder,
                                        FlightDetector::AirfieldLookup airfieldLookup,
                                        const QString& directory,
                                        QObject* parent)
    : QObject(parent)
    , m_host(host)
    , m_recorder(recorder)
    , m_detector(new FlightDetector(std::move(airfieldLookup), this))
    , m_flightInProgressFile(directory + u"/flight-in-progress.json"_s)
    , m_unsavedFlightsFile(directory + u"/unsaved-flights.json"_s)
{
    // Takeoff and landing, as the detector finds them
    connect(m_detector, &FlightDetector::detectionStateChanged, this, &FlightSession::onDetectionStateChanged);
    connect(m_detector, &FlightDetector::takeoffDetected, this, &FlightSession::onTakeoffDetected);
    connect(m_detector, &FlightDetector::landingDetected, this, &FlightSession::onLandingDetected);

    // The recorder writes the track of the flight in progress to its file as
    // it is recorded. Note the file in the flight as soon as it exists.
    connect(m_recorder, &FlightRecorder::trackFileStarted, this, &FlightSession::onTrackFileStarted);

    // Keep the note of the flight in progress up to date
    m_flightInProgressTimer.setInterval(60 * 1000); // once a minute
    connect(&m_flightInProgressTimer, &QTimer::timeout, this, &FlightSession::saveFlightInProgress);

    // Try again to store flights that could not be stored at their landing
    m_unsavedFlightsTimer.setInterval(60 * 1000); // once a minute
    connect(&m_unsavedFlightsTimer, &QTimer::timeout, this, &FlightSession::storeUnsavedFlights);
}


//
// State
//

auto Flightlog::FlightSession::detectionState() const -> FlightDetector::DetectionState
{
    return m_detector->detectionState();
}


//
// Position fixes and what the user does
//

void Flightlog::FlightSession::processFix(const FlightDetector::Input& fix, Units::Distance pressureAltitude)
{
    // Only run auto-detection if the setting is enabled
    if (!m_host->detectionEnabled()) {
        // If detection was in progress when disabled, reset state
        if (m_detector->detectionState() != FlightDetector::Idle) {
            m_detector->resetDetection();
        }
        return;
    }

    // Record the track while the detector is not idle: from the takeoff
    // phase on, so that the track includes the takeoff roll. The recorder
    // comes before the detector by choice, not by need. A fix is recorded
    // by the state that the detector was in before it saw the fix: the fix
    // that confirms a landing is in the track, the fix that starts a takeoff
    // phase is not. In the other order it would be the other way round.
    if (m_host->trackRecordingEnabled() && (m_detector->detectionState() != FlightDetector::Idle)) {
        TrackPoint point;
        point.coordinate = fix.coordinate;
        if (fix.altitudeAMSL.isFinite()) {
            point.coordinate.setAltitude(fix.altitudeAMSL.toM());
        }
        point.timestamp = fix.timestamp;
        if (pressureAltitude.isFinite()) {
            point.pressureAltitude = pressureAltitude.toM();
        }
        m_recorder->addFix(point);
    }

    m_detector->process(fix);
}


void Flightlog::FlightSession::endFlight(const QDateTime& time, const QGeoCoordinate& position)
{
    m_detector->endFlight(time, position);
}


void Flightlog::FlightSession::stopDetection()
{
    // Reset the detector's own state machine so it doesn't stay stuck in
    // InFlight/LandingPhase — otherwise a later endFlight() call would still
    // pass the detector's guard and report a landing for a flight that
    // m_currentFlightUuid (cleared below) can no longer identify.
    if (m_detector->detectionState() != FlightDetector::Idle) {
        m_detector->resetDetection();
    }

    // If a flight was being recorded, discard the in-memory GPS track so it
    // doesn't appear frozen on the map or bleed into the next flight. The
    // flight entry itself (with its start time) is kept in the log — the
    // pilot can edit it manually.
    if (!m_currentFlightUuid.isNull()) {
        m_recorder->clearTrack();
        forgetFlightInProgress();
    }
}


void Flightlog::FlightSession::giveUpFlight(const QUuid& uuid)
{
    if (uuid.isNull()) {
        return;
    }

    // If the landing of the flight is still waiting to be stored, give it up
    dropUnsavedFlight(uuid);

    // If the flight in progress is removed, reset tracking
    if (uuid == m_currentFlightUuid) {
        forgetFlightInProgress();
        if (m_detector->detectionState() != FlightDetector::Idle) {
            m_detector->resetDetection();
        }
        m_recorder->clearTrack();
    }
}


void Flightlog::FlightSession::giveUpAllFlights()
{
    if (m_detector->detectionState() != FlightDetector::Idle) {
        m_detector->resetDetection();
    }
    if (!m_currentFlightUuid.isNull()) {
        forgetFlightInProgress();
        m_recorder->clearTrack();
    }

    // Flights that are waiting to be stored go with the log, so that none of
    // them comes back into the cleared log
    for (auto& flight : m_unsavedFlights) {
        m_recorder->removeTrack(flight);
    }
    m_unsavedFlights.clear();
    writeUnsavedFlights();
    m_unsavedFlightsTimer.stop();
}


//
// What the detector and the recorder report
//

void Flightlog::FlightSession::onDetectionStateChanged()
{
    if (m_detector->detectionState() == FlightDetector::Idle) {
        // An idle detector means that there is no live track. A takeoff
        // phase that ends without a takeoff leaves points in the recorder;
        // discard them. At a landing, onLandingDetected() has run before and
        // has saved and cleared the track already.
        m_recorder->clearTrack();
    }
    // A touch-and-go changes the landing count of the flight in progress
    saveFlightInProgress();
    emit detectionStateChanged();
}


void Flightlog::FlightSession::onTakeoffDetected(const QString& departureICAO,
                                                 const QGeoCoordinate& departureCoordinate,
                                                 const QDateTime& startTime)
{
    Flight flight;
    flight.setDepartureICAO(departureICAO);
    flight.setDepartureCoordinate(departureCoordinate);
    flight.setStartTime(startTime);
    flight.setAircraftCallsign(m_host->aircraftName());

    // Add the preliminary flight entry so it appears in the log immediately.
    // If it cannot be stored, the host has reported that. The flight is then
    // kept in m_takeoffFlight, and onLandingDetected() tries again.
    m_host->storeFlight(flight, nullptr);

    // Track which flight is in progress by its stable UUID
    m_takeoffFlight = flight;
    setFlightInProgress(flight.uuid());

    // From now on, the recorder writes the track to its file as it is
    // recorded. It reports the file through onTrackFileStarted().
    m_recorder->beginFlight(flight);

    // Note that a flight is in progress, see resumeFlightInProgress()
    saveFlightInProgress();
    m_flightInProgressTimer.start();

    emit takeoffDetected(departureICAO, startTime);
}


void Flightlog::FlightSession::onTrackFileStarted(const QString& trackFile)
{
    if (m_currentFlightUuid.isNull()) {
        return;
    }
    if (m_takeoffFlight.uuid() == m_currentFlightUuid) {
        m_takeoffFlight.setTrackFile(trackFile);
    }

    // The flight is not in the log if it could not be stored at takeoff
    auto flight = m_host->findFlight(m_currentFlightUuid);
    if (!flight.has_value()) {
        return;
    }
    flight->setTrackFile(trackFile);
    // On failure, the host has reported that. The landing sets the track
    // file again.
    m_host->storeFlight(*flight, nullptr);
}


void Flightlog::FlightSession::onLandingDetected(const QString& arrivalICAO,
                                                 const QGeoCoordinate& arrivalCoordinate,
                                                 const QDateTime& landingTime,
                                                 int landingCount)
{
    // Complete the flight in progress. It is not in the log if it could not
    // be stored at takeoff; then complete the flight as created at takeoff,
    // and try to add it now.
    const auto storedFlight = m_currentFlightUuid.isNull() ? std::nullopt : m_host->findFlight(m_currentFlightUuid);
    const bool savedAtTakeoff = storedFlight.has_value();
    if (savedAtTakeoff
        || (!m_currentFlightUuid.isNull() && m_takeoffFlight.uuid() == m_currentFlightUuid)) {
        auto flight = savedAtTakeoff ? *storedFlight : m_takeoffFlight;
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
        if (m_host->trackRecordingEnabled()) {
            if (m_recorder->saveTrack(flight)) {
                // Take the geo path before the recorder is cleared
                trackPath = m_recorder->trackGeoPath();
            } else {
                emit trackNotSaved(flight.departureICAO());
            }
        }
        m_recorder->clearTrack();
        if (!m_host->trackRecordingEnabled()) {
            // Recording was switched off during the flight. The track is not
            // kept then; delete what has been written of it.
            m_recorder->removeTrack(flight);
        }

        // If the flight cannot be stored, the log is unchanged. The flight
        // is then kept, with its track file, and storeUnsavedFlights() tries
        // again.
        QString error;
        if (!m_host->storeFlight(flight, &error)) {
            keepUnsavedFlight(flight);
            emit flightNotSaved(flight.departureICAO(), error);
        }

        emit flightCompleted(flight.uuid(), flight.trackFile(), trackPath);
    }

    // Flight recording is complete
    forgetFlightInProgress();

    emit landingDetected(arrivalICAO, landingTime);
}


//
// The note of the flight in progress
//

void Flightlog::FlightSession::saveFlightInProgress()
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
    json[u"lastSeen"_s] = m_host->currentTime().toUTC().toString(Qt::ISODate);

    // If the file cannot be written, the flight is not resumed after the app
    // has ended. The flight log itself is not affected.
    QSaveFile file(m_flightInProgressFile);
    if (!file.open(QIODevice::WriteOnly)) {
        return;
    }
    file.write(QJsonDocument(json).toJson(QJsonDocument::Compact));
    file.commit();
}


void Flightlog::FlightSession::forgetFlightInProgress()
{
    setFlightInProgress({});
    m_flightInProgressTimer.stop();
    QFile::remove(m_flightInProgressFile);
}


void Flightlog::FlightSession::setFlightInProgress(const QUuid& uuid)
{
    if (uuid == m_currentFlightUuid) {
        return;
    }
    m_currentFlightUuid = uuid;
    emit flightInProgressChanged();
}


void Flightlog::FlightSession::resumeFlightInProgress()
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
    const auto age = lastSeen.secsTo(m_host->currentTime());
    if ((age < 0) || (age > resumeWindowS)) {
        return;
    }
    if (!m_host->detectionEnabled()) {
        return;
    }
    const auto flight = m_host->findFlight(uuid);
    if (!flight.has_value()) {
        return;
    }
    if (!flight->startTime().isValid() || flight->landingTime().isValid()) {
        return;
    }

    m_takeoffFlight = *flight;
    setFlightInProgress(uuid);
    m_recorder->resumeFlight(*flight);
    // Emits detectionStateChanged(), which writes the file
    m_detector->resumeFlight(flight->startTime(), landingCount);
    m_flightInProgressTimer.start();
}


//
// Flights that could not be stored at their landing
//

void Flightlog::FlightSession::keepUnsavedFlight(const Flight& flight)
{
    dropUnsavedFlight(flight.uuid());
    m_unsavedFlights.append(flight);
    writeUnsavedFlights();
    m_unsavedFlightsTimer.start();
}


void Flightlog::FlightSession::dropUnsavedFlight(const QUuid& uuid)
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


void Flightlog::FlightSession::writeUnsavedFlights()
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


void Flightlog::FlightSession::loadUnsavedFlights()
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


void Flightlog::FlightSession::storeUnsavedFlights()
{
    QList<Flight> remaining;
    for (const auto& unsaved : std::as_const(m_unsavedFlights)) {
        // The reason of a failure is not reported: the pilot has been told
        // at the landing that the flight is kept and tried again.
        QString error;

        const auto storedFlight = m_host->findFlight(unsaved.uuid());
        if (!storedFlight.has_value()) {
            // The flight could not be stored at takeoff either
            if (!m_host->storeFlight(unsaved, &error)) {
                remaining.append(unsaved);
            }
            continue;
        }

        // The flight is in the log as stored at takeoff. The pilot may have
        // edited the entry since.
        auto flight = *storedFlight;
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
        if (!m_host->storeFlight(flight, &error)) {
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
