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

#include <memory>

#include <QGeoPath>
#include <QQmlEngine>
#include <QUuid>
#include <QVariant>

#include "GlobalObject.h"
#include "flightlog/Flight.h"
#include "flightlog/FlightDetector.h"
#include "flightlog/FlightLogModel.h"
#include "flightlog/FlightSession.h"
#include "geomaps/Waypoint.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

class FlightLogBackground;
class FlightLogStorage;
class FlightRecorder;

/*! \brief Result of an import of flights into the flight log
 *
 *  This is what FlightLog::importFromJSON() returns.
 */
class FlightLogImportResult
{
    Q_GADGET
    QML_VALUE_TYPE(flightLogImportResult)

    /*! \brief Translated error message
     *
     *  Empty if the import succeeded. An import that finds no new flights in
     *  the file is a success.
     */
    Q_PROPERTY(QString error READ error)

    /*! \brief Number of flights that the import added to the log
     *
     *  Zero if the import failed.
     */
    Q_PROPERTY(qsizetype count READ count)

    /*! \brief Translated message that tells the user what a successful import did
     *
     *  The number of flights is shown in label form ("Flights imported: 3"),
     *  so that the words do not depend on it. Empty if the import failed.
     */
    Q_PROPERTY(QString message READ message)

public:
    /*! \brief Getter function for property of the same name
     *
     *  @returns Property error
     */
    [[nodiscard]] auto error() const -> QString { return m_error; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property count
     */
    [[nodiscard]] auto count() const -> qsizetype { return m_count; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property message
     */
    [[nodiscard]] auto message() const -> QString { return m_message; }

private:
    friend class FlightLog;

    QString m_error;
    qsizetype m_count {0};
    QString m_message;
};

/*! \brief Flight log manager with automatic flight detection
 *
 *  This class manages a persistent list of flight log entries and provides
 *  CRUD operations for flights. The automatic recording of flights is
 *  delegated to a FlightSession: it runs the FlightDetector, whose rules are
 *  made for powered aircraft, and writes the flights that the detector finds
 *  to the log. This class is the host of the session, see
 *  FlightSession::Host; it tells the pilot about takeoffs and landings and
 *  chooses the track that the map shows.
 *
 *  The detection state is forwarded from the FlightSession and exposed to
 *  QML via the detectionState property.
 */

class FlightLog : public GlobalObject, private FlightSession::Host
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:

    //
    // Constructors and Destructors
    //

    /*! \brief Standard constructor
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightLog(QObject* parent = nullptr);

    // deferred initialization
    void deferredInitialization() override;

    // No default constructor, important for QML singleton
    explicit FlightLog() = delete;

    /*! \brief Standard destructor */
    ~FlightLog() override;

    // factory function for QML singleton
    static FlightLog* create(QQmlEngine* /*unused*/, QJSEngine* /*unused*/)
    {
        return GlobalObject::flightLog();
    }


    //
    // PROPERTIES
    //

    /*! \brief Model listing all recorded flights, newest first
     *
     *  Views bind to this model through a NameFilterProxyModel, see
     *  FlightLogModel. The model is owned by this object.
     */
    Q_PROPERTY(Flightlog::FlightLogModel* flightsModel READ flightsModel CONSTANT)
    [[nodiscard]] auto flightsModel() const -> FlightLogModel* { return m_model; }

    /*! \brief Current state of the automatic detection state machine */
    Q_PROPERTY(Flightlog::FlightDetector::DetectionState detectionState READ detectionState NOTIFY detectionStateChanged)
    [[nodiscard]] auto detectionState() const -> FlightDetector::DetectionState;

    /*! \brief Takeoff time of the flight in progress
     *
     *  Invalid while no flight is in progress.
     */
    Q_PROPERTY(QDateTime currentFlightStartTime READ currentFlightStartTime NOTIFY currentFlightStartTimeChanged)
    [[nodiscard]] auto currentFlightStartTime() const -> QDateTime { return m_currentFlightStartTime; }

    /*! \brief Number of recorded flights */
    Q_PROPERTY(int count READ count NOTIFY flightsChanged)
    [[nodiscard]] auto count() const -> int { return m_model->rowCount(); }

    /*! \brief Coordinates of the track currently displayed on the map
     *
     *  Returns the geo path of the selected saved track, or the live
     *  recording track if in flight and no saved track is selected.
     *  The live track is shown from the confirmed takeoff on, and then
     *  includes the takeoff roll; it is not shown during the takeoff phase.
     *  Empty when no track is displayed.
     */
    Q_PROPERTY(QGeoPath displayedTrackPath READ displayedTrackPath NOTIFY displayedTrackPathChanged)
    [[nodiscard]] auto displayedTrackPath() const -> QGeoPath;

    /*! \brief UUID of the flight whose track is displayed, or empty string if none
     *
     *  This is the flight whose saved track is on the map. Returns an empty
     *  string when showing the live track or no track.
     */
    Q_PROPERTY(QString displayedTrackUuid READ displayedTrackUuid NOTIFY displayedTrackUuidChanged)
    [[nodiscard]] auto displayedTrackUuid() const -> QString;

    /*! \brief UUID of the flight in progress, or empty string if none
     *
     *  This is the flight whose landing the app is waiting for, from the
     *  confirmed takeoff to the landing. The flight cannot be edited then:
     *  the landing would overwrite the edit, or the edit the landing.
     *  Removing the flight stops its recording.
     */
    Q_PROPERTY(QString flightInProgressUuid READ flightInProgressUuid NOTIFY flightInProgressUuidChanged)
    [[nodiscard]] auto flightInProgressUuid() const -> QString;


    //
    // Methods
    //

    /*! \brief Save a flight in the log
     *
     *  The UUID identifies a flight in the log. If the log contains a flight
     *  with the UUID of @p flight, that flight is replaced by @p flight.
     *  Otherwise @p flight is added to the log.
     *
     *  A coordinate that is missing in @p flight is looked up in the maps by
     *  the code of its airfield, if possible; see resolveCoordinates(). The
     *  flight editor delivers the flight for this method, see
     *  FlightEditor::result.
     *
     *  @param flight The flight to save
     *
     *  @returns True if the flight was saved. False if it could not be
     *  stored; saveError() has been emitted then, and the log is unchanged.
     */
    Q_INVOKABLE bool save(const Flightlog::Flight& flight);

    /*! \brief Remove a flight from the log by UUID
     *
     *  Does nothing if no flight with the given UUID exists.
     *
     *  @param uuid The UUID of the flight to remove (with or without braces)
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool removeFlight(const QString& uuid);

    /*! \brief Remove multiple flights from the log by UUID
     *
     *  Removes all flights whose UUIDs appear in @p uuids. Saves exactly
     *  once regardless of how many are removed; flightsModel announces every
     *  removed flight as a row removal. Does nothing if none of the UUIDs
     *  match.
     *
     *  @param uuids UUIDs of the flights to remove (with or without braces)
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool removeFlights(const QStringList& uuids);

    /*! \brief Remove all flights from the log
     *
     *  Deletes every flight entry and its associated track file, saves, and
     *  resets flightsModel.
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool clearFlights();

    /*! \brief Look up the coordinates that a flight is missing
     *
     *  Sets the departure and the arrival coordinate of the flight to the
     *  position that the maps have for its airfield. A coordinate that the
     *  flight already has is left alone: it may come from a real GPS fix
     *  (automatic flight detection, or the "End Flight" button), which is
     *  more trustworthy than the charted position of the airfield. A
     *  coordinate whose airfield is not in the maps stays invalid.
     *
     *  @param flight The flight
     */
    static void resolveCoordinates(Flightlog::Flight& flight);

    /*! \brief Manually end the current in-flight recording
     *
     *  Delegates to the FlightDetector. If the detector is in
     *  InFlight or LandingPhase state, it completes the flight entry with
     *  the current UTC time. Does nothing if not in InFlight or LandingPhase.
     */
    Q_INVOKABLE void endFlight();

    /*! \brief Find the last arrival ICAO for a given aircraft
     *
     *  Searches the flight log for the most recent flight with the
     *  given aircraft callsign and returns its arrival ICAO code.
     *  Returns an empty string if no matching flight is found.
     *
     *  @param aircraftCallsign The callsign to search for
     *  @returns Arrival ICAO of the most recent matching flight
     */
    Q_INVOKABLE QString lastArrivalICAO(const QString& aircraftCallsign) const;

    /*! \brief Find the nearest airfield within 5 km
     *
     *  Returns the closest airfield (type "AD") to the given position,
     *  provided it is within @p proximityM metres. Returns an invalid Waypoint if none found.
     *  If no position is given (or an invalid one), the current position from
     *  PositionProvider::positionInfo is used. If there is no current
     *  position, an invalid Waypoint is returned: the last valid coordinate
     *  may be old and is not used.
     *
     *  @param position The geographic position to search near (default: current GPS position)
     *  @param proximityM Maximum search radius in metres (default: 5000)
     *  @returns The nearest airfield, or an invalid Waypoint
     */
    Q_INVOKABLE static GeoMaps::Waypoint nearestAirfield(const QGeoCoordinate& position = {}, double proximityM = 5000.0);

    /*! \brief Airfield where the device is on the ground now
     *
     *  Returns nearestAirfield() for the current position, but only if the
     *  device is not flying: the flight detector is idle, and the ground
     *  speed is unknown or below the takeoff speed that the flight detector
     *  works with.
     *  The speed test also works while automatic flight detection is off,
     *  and for an aircraft without a configured minimum speed.
     *
     *  @returns The airfield, or an invalid Waypoint
     */
    [[nodiscard]] Q_INVOKABLE GeoMaps::Waypoint currentAirfield() const;

    /*! \brief Name of the active aircraft, as it goes into the flight log
     *
     *  This is the callsign of the active aircraft. The user need not enter
     *  a callsign, neither in this version nor in earlier ones. Without one,
     *  the name of the library entry tells at least which aircraft it was.
     *
     *  @returns The name, or an empty string if no aircraft is active
     */
    [[nodiscard]] Q_INVOKABLE QString aircraftName() const override;

    /*! \brief Get IGC track content for a flight
     *
     *  Returns the IGC file ready for sharing: the fixes as they were
     *  recorded, with a header that names pilot and aircraft as they are in
     *  the flight log now. See FlightRecorder::exportToIGC().
     *  Returns an empty array if the flight has no track or the file cannot be read.
     *
     *  @param uuid UUID of the flight to export (with or without braces)
     *  @returns IGC file content, or empty
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToIGC(const QString& uuid) const;

    /*! \brief Generate ForeFlight CSV content for all flights of the log
     *
     *  Returns the CSV bytes ready for sharing.
     *
     *  @returns CSV content as UTF-8, or empty if the log has no flights
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToForeFlight() const;

    /*! \brief Generate ForeFlight CSV content for selected flights
     *
     *  Returns the CSV bytes ready for sharing. The flights are in the order
     *  of the log, not in the order of @p uuids.
     *
     *  @param uuids UUIDs of the flights to include (with or without braces).
     *  An empty list selects no flight; use exportToForeFlight() without
     *  argument for the whole log.
     *  @returns CSV content as UTF-8, or empty if no matching flights
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToForeFlight(const QStringList& uuids) const;

    /*! \brief Generate JSON content for all flights of the log
     *
     *  Returns the JSON bytes ready for sharing, in the format produced by
     *  FlightLogExportJSON.
     *
     *  The export is for the exchange of flight entries, not a backup: it
     *  contains neither the GPS tracks nor the names of the track files.
     *
     *  @returns JSON content, or empty if the log has no flights
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToJSON() const;

    /*! \brief Generate JSON content for selected flights
     *
     *  Like exportToJSON() without argument, for the given flights only. The
     *  flights are in the order of the log, not in the order of @p uuids.
     *
     *  @param uuids UUIDs of the flights to include (with or without braces).
     *  An empty list selects no flight; use exportToJSON() without argument
     *  for the whole log.
     *  @returns JSON content, or empty if no matching flights
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToJSON(const QStringList& uuids) const;

    /*! \brief Import flights from a JSON file
     *
     *  Reads a JSON file in the format produced by exportToJSON(), and adds
     *  every flight whose UUID isn't already present in the log. A flight
     *  whose UUID matches an existing entry is skipped. Coordinates are
     *  filled in from the ICAO code for any imported flight that doesn't
     *  already carry one.
     *
     *  @param fileName Path of the file to import (a leading "file://" prefix is stripped)
     *  @returns Result of the import: an error message, or the number of
     *  flights that were added and a message for the user
     */
    [[nodiscard]] Q_INVOKABLE Flightlog::FlightLogImportResult importFromJSON(const QString& fileName);

    /*! \brief Delete the recorded track for a flight
     *
     *  Removes the IGC file from disk and clears the trackFile
     *  property on the flight entry.
     *
     *  @param uuid UUID of the flight whose track to delete (with or without braces)
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, if the flight is in progress and its track is still being
     *  written, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool removeTrack(const QString& uuid);

    /*! \brief Show a flight's track on the map
     *
     *  Loads the track if needed and sets it as the displayed track.
     *  Only one track can be displayed at a time.
     *
     *  @param uuid UUID of the flight whose track to show (with or without braces)
     *
     *  @returns True if the track is now displayed. False if the flight is
     *  unknown, has no track, or its track file cannot be read.
     */
    Q_INVOKABLE bool showTrack(const QString& uuid);

    /*! \brief Hide the currently displayed track from the map */
    Q_INVOKABLE void hideTrack();

signals:
    /*! \brief Notifier signal
     *
     *  Emitted whenever flightsModel changes: when flights are added, removed
     *  or changed, and when the model is reset.
     */
    void flightsChanged();

    /*! \brief Notifier signal */
    void detectionStateChanged();

    /*! \brief Notifier signal */
    void currentFlightStartTimeChanged();

    /*! \brief Notifier signal
     *
     *  Emitted also for every point that is added to the live track.
     */
    void displayedTrackPathChanged();

    /*! \brief Notifier signal
     *
     *  Emitted when the saved track of another flight, or no saved track, is
     *  displayed. Not emitted while the live track grows.
     */
    void displayedTrackUuidChanged();

    /*! \brief Notifier signal */
    void flightInProgressUuidChanged();

    /*! \brief Emitted when a takeoff is detected
     *
     *  @param time The takeoff time as a human-readable UTC string (HH:mm)
     */
    void takeoffDetected(const QString& time);

    /*! \brief Emitted when a landing is detected
     *
     *  @param time The landing time as a human-readable UTC string (HH:mm)
     */
    void landingDetected(const QString& time);

    /*! \brief Emitted when the flight log or a track cannot be read or saved
     *
     *  A change that cannot be saved is not made: the list of flights
     *  always matches what is stored.
     *
     *  @param message Human-readable error description. It says what
     *  happened to the flight log and can be shown to the user as it is.
     */
    void saveError(const QString& message);

    /*! \brief Emitted when background location access is missing or insufficient
     *
     *  Automatic flight detection may not continue reliably while the app
     *  is in the background. On iOS, the user needs to grant "Always"
     *  location access. On Android, the user switched detection on but did
     *  not grant location access, so Android does not allow the foreground
     *  service that keeps detection running in the background.
     *
     *  @param message Human-readable description, suitable for display
     */
    void backgroundLocationUnavailable(const QString& message);

private slots:
    // A position update: hand the fix to the session
    void onPositionUpdated();

    // The session reports a new state of the flight detector
    void onDetectionStateChanged();

    // Handle auto-detection setting change: tells m_background, then starts
    // positioning or ends the detection. Also called once at startup if the
    // setting is on. userInitiated is true when the user changed the setting,
    // and false for the persisted setting at startup. Only a user-initiated
    // change may show a permission dialog.
    void onAutoFlightDetectionChanged(bool userInitiated);

    // The session reports a takeoff. The entry of the flight is in the log.
    void onTakeoffDetected(const QString& departureICAO, const QDateTime& startTime);

    // The session reports that it has completed the flight in progress, and
    // has tried to store it. Choose what the map shows from now on.
    void onFlightCompleted(const QUuid& uuid, const QString& trackFile, const QGeoPath& trackPath);

    // The session reports a landing
    void onLandingDetected(const QString& arrivalICAO, const QDateTime& landingTime);

private:
    Q_DISABLE_COPY_MOVE(FlightLog)

    //
    // FlightSession::Host: what the session needs from the app
    //

    [[nodiscard]] auto findFlight(const QUuid& uuid) const -> std::optional<Flight> override;

    // Write a flight to the database and then to the list. If the list has
    // no flight with the UUID of the flight, the flight is added, with its
    // coordinates resolved; otherwise it replaces the flight in the list.
    // This method persists first: if the flight cannot be written, the list
    // is unchanged, so that the list always matches what is stored.
    //
    // 'error' is as in FlightLogStorage::upsert(): if it is null, a failure
    // is reported with saveError(); otherwise the caller takes over the
    // report and finds the reason in *error.
    //
    // Returns true on success. Also used by this class itself.
    auto storeFlight(const Flight& flight, QString* error) -> bool override;

    [[nodiscard]] auto detectionEnabled() const -> bool override;
    [[nodiscard]] auto trackRecordingEnabled() const -> bool override;
    [[nodiscard]] auto currentTime() const -> QDateTime override;

    // The airfield nearest to a position, at any distance, as the flight
    // detector asks for it. The detector does not look at the maps itself,
    // see FlightDetector.
    [[nodiscard]] static auto lookupAirfield(const QGeoCoordinate& position) -> std::optional<FlightDetector::Airfield>;

    // Ground speed above which currentAirfield() takes the aircraft to be
    // flying. This is the minimum speed of the current aircraft, or
    // defaultTakeoffSpeedKMH if the aircraft has none configured. The flight
    // detector has its own speeds, see FlightDetector.
    [[nodiscard]] static auto takeoffSpeed() -> Units::Speed;

    // Takeoff speed for an aircraft without configured minimum speed
    static constexpr double defaultTakeoffSpeedKMH = 50.0;

    // Load flights via m_storage
    void load();

    // Recompute m_currentFlightStartTime from the flight in progress, and emit
    // currentFlightStartTimeChanged() if it changed
    void updateCurrentFlightStartTime();

    // Collect the flights matching the given UUID strings, in log order
    [[nodiscard]] auto flightsForUuids(const QStringList& uuids) const -> QList<Flight>;

    // The flights of the log (owned by this object). Sole owner of the
    // flight list; this class persists a change before it changes the model.
    FlightLogModel* m_model {nullptr};

    // Start time of the flight in progress, kept up to date by
    // updateCurrentFlightStartTime(), so that it also follows edits of that
    // flight
    QDateTime m_currentFlightStartTime;

    // Start time of the flight in progress, as detected at its takeoff. Used
    // if the flight is not in the list, because it could not be saved at
    // takeoff. Invalid while no flight is in progress.
    QDateTime m_takeoffTime;

    // UUID of the flight whose saved track is displayed, or null if the
    // live track or no track is displayed
    QUuid m_displayedTrackUuid;

    // Cached geo path for the displayed saved track
    QGeoPath m_displayedTrackPath;

    // Display the saved track of the flight with the given UUID, whose geo
    // path is 'path'. With a null UUID, display no saved track; the map then
    // shows the live track, if there is one. Emits
    // displayedTrackPathChanged(), and displayedTrackUuidChanged() if the
    // UUID changes.
    void setDisplayedTrack(const QUuid& uuid, const QGeoPath& path);

    // The flight recorder (owned by this object). The session tells it when
    // to record; this class uses it to read and delete the tracks of stored
    // flights, and to show the live track.
    std::unique_ptr<FlightRecorder> m_recorder;

    // The persistent storage backend (owned by this object)
    std::unique_ptr<FlightLogStorage> m_storage;

    // The automatic recording of flights: flight detector, flight in
    // progress, flights that are waiting to be stored (owned by this
    // object). Declared after m_recorder, which it uses, so that it is
    // destroyed first.
    std::unique_ptr<FlightSession> m_session;

    // What the platform needs to go on monitoring the flight while the app is
    // in the background: Android foreground service, permissions, notifications
    // (owned by this object)
    std::unique_ptr<FlightLogBackground> m_background;
};

} // namespace Flightlog
