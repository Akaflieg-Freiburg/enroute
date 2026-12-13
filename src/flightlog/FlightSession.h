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

#include <QGeoPath>
#include <QObject>
#include <QTimer>

#include <optional>

#include "flightlog/Flight.h"
#include "flightlog/FlightDetector.h"
#include "units/Distance.h"

namespace Flightlog {

class FlightRecorder;

/*! \brief Automatic recording of flights
 *
 *  This class turns what the flight detector finds into entries of the
 *  flight log. It owns the flight detector and feeds it with position fixes.
 *  At a takeoff, it creates the entry of the flight and tells the flight
 *  recorder to write the track. At the landing, it completes the entry and
 *  the track.
 *
 *  The class also looks after the two things that can go wrong during a
 *  flight.
 *
 *  - **The app ends during the flight.** While a flight is in progress, the
 *    class keeps a note of it in the file flight-in-progress.json. At the
 *    next start, resumeFlightInProgress() takes the flight up again if the
 *    note is recent enough.
 *
 *  - **The flight cannot be stored.** A flight that cannot be stored at its
 *    takeoff is kept in memory and stored at the landing. A flight that
 *    cannot be stored at its landing is kept in the file
 *    unsaved-flights.json, and the class tries once a minute, and at the
 *    next start, to store it.
 *
 *  The class does not use other parts of the app, so that it can be tested
 *  on its own. Whatever it needs from the app, it gets through the interface
 *  Host, which FlightLog implements: the flights of the log, the settings,
 *  the name of the aircraft and the time. It does not show anything to the
 *  user either: it reports what happens with signals, and FlightLog decides
 *  what to tell the user and what to show on the map.
 */
class FlightSession : public QObject
{
    Q_OBJECT

public:
    /*! \brief What the session needs from the app
     *
     *  FlightLog implements this interface. The unit tests use an
     *  implementation of their own.
     */
    class Host
    {
    public:
        virtual ~Host() = default;

        /*! \brief Look up a flight of the flight log
         *
         *  @param uuid The UUID of the flight
         *  @returns The flight, or nothing if the log has no flight with
         *  that UUID
         */
        [[nodiscard]] virtual auto findFlight(const QUuid& uuid) const -> std::optional<Flight> = 0;

        /*! \brief Store a flight in the flight log
         *
         *  Adds the flight to the log, or replaces the flight of the log
         *  that has the same UUID. If the flight cannot be stored, the log
         *  is unchanged.
         *
         *  @param flight The flight
         *  @param error If this is not null, the caller takes over the
         *  report of a failure, and the reason of the failure is written to
         *  *error. If it is null, the host reports the failure to the user.
         *  @returns True on success
         */
        virtual auto storeFlight(const Flight& flight, QString* error) -> bool = 0;

        /*! \brief Setting: automatic flight detection
         *
         *  @returns True if flights are to be detected
         */
        [[nodiscard]] virtual auto detectionEnabled() const -> bool = 0;

        /*! \brief Setting: recording of GPS tracks
         *
         *  @returns True if the tracks of flights are to be recorded
         */
        [[nodiscard]] virtual auto trackRecordingEnabled() const -> bool = 0;

        /*! \brief Name of the current aircraft
         *
         *  @returns The name that goes into the entry of a flight at its
         *  takeoff, typically the callsign
         */
        [[nodiscard]] virtual auto aircraftName() const -> QString = 0;

        /*! \brief The current time
         *
         *  @returns The current time, in UTC
         */
        [[nodiscard]] virtual auto currentTime() const -> QDateTime = 0;
    };

    /*! \brief Standard constructor
     *
     *  The constructor does not call the host, so that the host can create
     *  the session in its own constructor.
     *
     *  @param host The host. It must outlive this object.
     *  @param recorder The flight recorder. It must outlive this object. The
     *  session tells it when to record and for which flight; the host may
     *  use it to read and delete the tracks of stored flights.
     *  @param airfieldLookup Function that finds the airfield nearest to a
     *  position, for the flight detector
     *  @param directory Directory for the files flight-in-progress.json and
     *  unsaved-flights.json
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightSession(Host* host,
                           FlightRecorder* recorder,
                           FlightDetector::AirfieldLookup airfieldLookup,
                           const QString& directory,
                           QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~FlightSession() override = default;


    //
    // At startup
    //

    /*! \brief Take up the flights that could not be stored at their landing
     *
     *  Call this once at startup. The method reads unsaved-flights.json and
     *  tries to store the flights. Those that still cannot be stored are
     *  tried again once a minute.
     */
    void loadUnsavedFlights();

    /*! \brief Take up a flight that was in progress when the app ended
     *
     *  Call this once at startup, after loadUnsavedFlights(). If
     *  flight-in-progress.json says that a flight was in progress when the
     *  app ended, and the app was last seen alive at most resumeWindowS ago,
     *  the method takes the flight up again: the detector is in flight, and
     *  the recorder continues the track. The detector then ends the flight
     *  by its usual rules.
     *
     *  The flight is not resumed if detection is switched off, if the log
     *  does not have the flight, or if the flight has a landing time.
     */
    void resumeFlightInProgress();


    //
    // While the app runs
    //

    /*! \brief Process a position fix
     *
     *  Call this on every position update. If detection is on, the fix goes
     *  to the flight recorder, while the detector is not idle and track
     *  recording is on, and then to the flight detector. If detection is
     *  off, the method resets a detector that is not idle.
     *
     *  @param fix The position fix. A fix without valid timestamp or without
     *  valid coordinate is not recorded and does not move the detector.
     *  @param pressureAltitude Pressure altitude, not finite if unknown
     */
    void processFix(const FlightDetector::Input& fix, Units::Distance pressureAltitude = {});

    /*! \brief End the flight in progress by hand
     *
     *  See FlightDetector::endFlight().
     *
     *  @param time The landing time
     *  @param position The landing position, may be invalid if unknown
     */
    void endFlight(const QDateTime& time, const QGeoCoordinate& position);

    /*! \brief React to detection being switched off
     *
     *  Call this when the user has switched off automatic flight detection.
     *  The detector is reset. If a flight is in progress, its track so far
     *  is discarded and the flight is no longer followed. Its entry stays in
     *  the log, with the start time, for the pilot to complete.
     */
    void stopDetection();

    /*! \brief Give up a flight that is removed from the log
     *
     *  Call this for every flight that is removed from the flight log. If it
     *  is the flight in progress, the detector is reset and the track so far
     *  is discarded. If the flight is waiting to be stored, it is forgotten.
     *  Track files are not touched.
     *
     *  @param uuid The UUID of the flight
     */
    void giveUpFlight(const QUuid& uuid);

    /*! \brief Give up all flights, because the log is cleared
     *
     *  The detector is reset, and the flight in progress is no longer
     *  followed. The flights that are waiting to be stored are forgotten,
     *  and their track files are deleted, so that none of them comes back
     *  into the cleared log.
     */
    void giveUpAllFlights();

    /*! \brief Try to store the flights that could not be stored at their
     *  landing
     *
     *  The session calls this once a minute while there are such flights. A
     *  failure is not reported: the pilot has been told at the landing.
     *
     *  - A flight that is not in the log is added.
     *  - A flight that is in the log without landing time is completed with
     *    its landing.
     *  - A flight that is in the log with a landing time is given up: the
     *    pilot has completed the entry in the meantime.
     */
    void storeUnsavedFlights();


    //
    // State
    //

    /*! \brief State of the flight detector
     *
     *  @returns The detection state
     */
    [[nodiscard]] auto detectionState() const -> FlightDetector::DetectionState;

    /*! \brief The flight in progress
     *
     *  @returns UUID of the flight whose landing the session is waiting for,
     *  or a null UUID if there is none
     */
    [[nodiscard]] auto flightInProgress() const -> QUuid { return m_currentFlightUuid; }

    /*! \brief The flights that are waiting to be stored
     *
     *  @returns The flights that are complete, but could not be stored at
     *  their landing
     */
    [[nodiscard]] auto unsavedFlights() const -> QList<Flight> { return m_unsavedFlights; }

    /*! \brief How recent the note of a flight in progress has to be
     *
     *  A flight is resumed if the app was last seen alive, with the flight
     *  in progress, at most this many seconds ago. If the aircraft has
     *  landed while the app was not running, the landing is logged at the
     *  restart, so this is also the largest error of that landing time.
     */
    static constexpr qint64 resumeWindowS = 10 * 60;

signals:
    /*! \brief Emitted when the state of the flight detector has changed
     *
     *  At a takeoff, takeoffDetected() is emitted first. At a landing,
     *  flightCompleted() and landingDetected() are emitted first.
     */
    void detectionStateChanged();

    /*! \brief Emitted when flightInProgress() has changed */
    void flightInProgressChanged();

    /*! \brief Emitted at a takeoff
     *
     *  When this signal is emitted, the entry of the flight is in the log,
     *  unless it could not be stored, and flightInProgress() is the flight.
     *
     *  @param departureICAO ICAO code of the departure airfield, may be empty
     *  @param startTime The takeoff time
     */
    void takeoffDetected(const QString& departureICAO, const QDateTime& startTime);

    /*! \brief Emitted at a landing, when the flight is complete
     *
     *  When this signal is emitted, the session has completed the entry and
     *  the track of the flight, and has tried to store the entry. The signal
     *  is emitted whether or not that worked. It is not emitted for a
     *  landing whose flight the session does not know.
     *
     *  @param uuid UUID of the flight
     *  @param trackFile The track file of the completed flight, empty if it
     *  has no track
     *  @param trackPath The track of the flight, empty if the track was not
     *  recorded or could not be saved
     */
    void flightCompleted(const QUuid& uuid, const QString& trackFile, const QGeoPath& trackPath);

    /*! \brief Emitted at a landing
     *
     *  This is the last signal of a landing but for
     *  detectionStateChanged(). There is no flight in progress any more.
     *
     *  @param arrivalICAO ICAO code of the arrival airfield, may be empty
     *  @param landingTime The landing time
     */
    void landingDetected(const QString& arrivalICAO, const QDateTime& landingTime);

    /*! \brief Emitted at a landing if the track could not be saved
     *
     *  The flight goes into the log without a track.
     *
     *  @param departureICAO ICAO code of the departure airfield of the
     *  flight, may be empty
     */
    void trackNotSaved(const QString& departureICAO);

    /*! \brief Emitted at a landing if the flight could not be stored
     *
     *  The session keeps the flight and tries again, see
     *  storeUnsavedFlights().
     *
     *  @param departureICAO ICAO code of the departure airfield of the
     *  flight, may be empty
     *  @param reason The reason of the failure
     */
    void flightNotSaved(const QString& departureICAO, const QString& reason);

private slots:
    // The detector has changed its state
    void onDetectionStateChanged();

    // The detector has found a takeoff
    void onTakeoffDetected(const QString& departureICAO,
                           const QGeoCoordinate& departureCoordinate,
                           const QDateTime& startTime);

    // The detector has found a landing
    void onLandingDetected(const QString& arrivalICAO,
                           const QGeoCoordinate& arrivalCoordinate,
                           const QDateTime& landingTime,
                           int landingCount);

    // The recorder has created the track file of the flight in progress
    void onTrackFileStarted(const QString& trackFile);

    // Write m_flightInProgressFile, if a flight is in progress
    void saveFlightInProgress();

private:
    Q_DISABLE_COPY_MOVE(FlightSession)

    // No flight is in progress any more: clear m_currentFlightUuid and
    // delete m_flightInProgressFile
    void forgetFlightInProgress();

    // Set m_currentFlightUuid, and emit flightInProgressChanged() if it
    // changes
    void setFlightInProgress(const QUuid& uuid);

    // Keep a flight that could not be stored at its landing
    void keepUnsavedFlight(const Flight& flight);

    // Give up the unsaved flight with the given UUID, if there is one. Its
    // track file is not touched.
    void dropUnsavedFlight(const QUuid& uuid);

    // Write m_unsavedFlights to m_unsavedFlightsFile, or delete the file if
    // there are none
    void writeUnsavedFlights();

    // The app around this object (not owned)
    Host* const m_host;

    // The flight recorder (not owned)
    FlightRecorder* const m_recorder;

    // The flight detector (owned by this object, as its QObject child).
    // Created in the constructor and never replaced, so it is never null.
    FlightDetector* const m_detector;

    // UUID of the flight in progress, or null if none
    QUuid m_currentFlightUuid;

    // The flight as created at takeoff. Used at landing if it is not in the
    // log because it could not be stored at takeoff, and only if its UUID is
    // m_currentFlightUuid.
    Flight m_takeoffFlight;

    // This file exists while a flight is in progress, so that the app can
    // take the flight up again if it ends during the flight, see
    // resumeFlightInProgress(). It holds the UUID of the flight, the landings
    // counted so far, and the time when it was last written. It is written at
    // takeoff, when the detector changes its state, and on every timeout of
    // m_flightInProgressTimer.
    const QString m_flightInProgressFile;
    QTimer m_flightInProgressTimer;

    // Flights that are complete, but could not be stored at their landing.
    // They are not in the log, or are there as stored at takeoff, without
    // the landing. storeUnsavedFlights() tries again to store them.
    QList<Flight> m_unsavedFlights;

    // Copy of m_unsavedFlights, in the format of the JSON export, so that the
    // flights outlast the end of the app. The file exists only while there
    // are such flights.
    const QString m_unsavedFlightsFile;

    // Runs storeUnsavedFlights() once a minute while there are unsaved
    // flights
    QTimer m_unsavedFlightsTimer;
};

} // namespace Flightlog
