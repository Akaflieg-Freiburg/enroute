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
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>
#include <QVariant>

#include "GlobalObject.h"
#include "flightlog/Flight.h"
#include "flightlog/FlightDetector.h"
#include "flightlog/FlightLogModel.h"
#include "geomaps/Waypoint.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

class FlightLogBackground;
class FlightLogStorage;
class FlightRecorder;

/*! \brief Flight log manager with automatic flight detection
 *
 *  This class manages a persistent list of flight log entries and provides
 *  CRUD operations for flights. Automatic takeoff/landing detection is
 *  delegated to a FlightDetector, whose rules are made for powered aircraft.
 *
 *  The detection state is forwarded from the FlightDetector and exposed to
 *  QML via the detectionState property.
 */

class FlightLog : public GlobalObject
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

    /*! \brief Whether GPS track recording is enabled
     *
     *  When true, the recorder captures track points during flight
     *  and saves them as IGC files on landing. Default is true.
     */
    Q_PROPERTY(bool trackRecording READ trackRecording WRITE setTrackRecording NOTIFY trackRecordingChanged)
    [[nodiscard]] auto trackRecording() const -> bool;
    void setTrackRecording(bool enabled);

    /*! \brief Whether the live trace of the current flight is shown on map
     *
     *  When true and trackRecording is true, the current in-memory live
     *  track is exposed through displayedTrackPath while no saved track is
     *  selected. Default is true.
     */
    Q_PROPERTY(bool showCurrentFlightTrace READ showCurrentFlightTrace WRITE setShowCurrentFlightTrace NOTIFY showCurrentFlightTraceChanged)
    [[nodiscard]] auto showCurrentFlightTrace() const -> bool;
    void setShowCurrentFlightTrace(bool enabled);


    //
    // Methods
    //

    /*! \brief Add a new flight to the log
     *
     *  The flight is prepended (newest first). Coordinates are resolved
     *  from the ICAO codes if possible.
     *
     *  The UUID identifies a flight in the log. If the log already contains
     *  a flight with the UUID of the given flight, this method does nothing.
     *  Use updateFlight() to change a flight that is in the log.
     *
     *  @param flight The flight to add
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool addFlight(const Flightlog::Flight& flight);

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

    /*! \brief Update an existing flight in the log
     *
     *  The flight that is stored is applyEdits() of the flight in the log
     *  and @p flight. See there for the rules, in particular for times and
     *  coordinates.
     *
     *  @param uuid UUID of the flight to update (with or without braces)
     *  @param flight The updated flight data
     *
     *  @returns True if the flight log was changed. False if there was nothing
     *  to do, or if the change could not be stored; in the latter case
     *  saveError() has been emitted.
     */
    Q_INVOKABLE bool updateFlight(const QString& uuid, const Flightlog::Flight& flight);

    /*! \brief Create a Flight value from individual field strings
     *
     *  This factory method is intended for QML use, where constructing
     *  a Q_GADGET value type with all properties is cumbersome.
     *
     *  The date and time strings are interpreted as UTC. A time that
     *  isValidTime() rejects, or any time combined with a date that
     *  isValidDate() rejects, yields an invalid QDateTime in the Flight.
     *  User interfaces should therefore check their input with these two
     *  methods before calling this one.
     *
     *  The date is the date of the start time. The other times are placed
     *  around the start time, so that a flight can pass midnight UTC: an
     *  off-block time later in the day than the start time belongs to the
     *  previous day, a landing time earlier in the day than the start time
     *  belongs to the next day, and the on-block time is the first such time
     *  that is not before the landing time (or the start time, if there is
     *  no landing time). Without a valid start time, all times are on the
     *  given date.
     *
     *  @param departureICAO ICAO code of departure airport
     *  @param arrivalICAO ICAO code of arrival airport
     *  @param date Date of the start time, in yyyy-MM-dd format
     *  @param offBlockTimeStr Off-block time string in a format that
     *  isValidTime() accepts, or empty
     *  @param startTimeStr Start time string, see isValidTime()
     *  @param landingTimeStr Landing time string, see isValidTime(), or empty
     *  @param onBlockTimeStr On-block time string, see isValidTime(), or empty
     *  @param pilotName Pilot name, or empty
     *  @param aircraftCallsign Aircraft callsign (e.g. D-KEBE), or empty
     *  @param comments Free-text comments, or empty
     *  @returns A new Flight with the given values
     */
    Q_INVOKABLE static Flightlog::Flight createFlight(
        const QString& departureICAO,
        const QString& arrivalICAO,
        const QString& date,
        const QString& offBlockTimeStr,
        const QString& startTimeStr,
        const QString& landingTimeStr,
        const QString& onBlockTimeStr,
        const QString& pilotName,
        const QString& aircraftCallsign,
        const QString& comments);

    /*! \brief Check a date string, as entered by the user
     *
     *  Leading and trailing whitespace is ignored.
     *
     *  @param date Date string
     *  @returns True if the string is a valid calendar date in yyyy-MM-dd
     *  format, so that createFlight() can interpret it
     */
    [[nodiscard]] Q_INVOKABLE static bool isValidDate(const QString& date);

    /*! \brief Check a time string, as entered by the user
     *
     *  Leading and trailing whitespace is ignored.
     *
     *  @param time Time string
     *  @returns True if the string is a valid time of day in HH:mm, H:mm,
     *  HHmm or Hmm format, so that createFlight() can interpret it
     */
    [[nodiscard]] Q_INVOKABLE static bool isValidTime(const QString& time);

    /*! \brief Bring a time string into the format HH:mm
     *
     *  Editors accept the time formats of isValidTime() while the user types,
     *  and show the time in one format once the input is finished.
     *
     *  @param time Time string
     *  @returns The time in HH:mm format if isValidTime() accepts @p time,
     *  and @p time unchanged otherwise
     */
    [[nodiscard]] Q_INVOKABLE static QString normalizedTime(const QString& time);

    /*! \brief Apply the result of editing to a flight
     *
     *  Computes the flight that results when the user edits @p original and
     *  the editor delivers @p edited. This is what updateFlight() stores, so
     *  that an editor can show the user the flight exactly as it will be
     *  saved.
     *
     *  The fields that the user can edit are taken from @p edited: airfield
     *  codes, the four times, pilot name, aircraft callsign, comments and
     *  landing count. Everything else is taken from @p original, with these
     *  rules.
     *
     *  - Editors work with a resolution of one minute. A time in @p edited
     *    that equals the time in @p original, cut to the full minute, counts
     *    as unchanged: the original time is kept, seconds included.
     *
     *  - A coordinate is kept as long as the code of its airfield is
     *    unchanged. Edits to unrelated fields therefore never replace a
     *    coordinate that came from a real GPS fix (automatic flight detection
     *    or the "End Flight" button) with the charted position of the
     *    airfield. If the code changes, the coordinate is discarded.
     *
     *  - A coordinate that is missing in the end is looked up in the maps by
     *    the code of its airfield, if possible.
     *
     *  @param original The flight before editing
     *  @param edited Flight that holds the edited fields
     *  @returns The flight after editing, with the identity of @p original
     */
    [[nodiscard]] Q_INVOKABLE static Flightlog::Flight applyEdits(const Flightlog::Flight& original, const Flightlog::Flight& edited);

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

    /*! \brief Get IGC track content for a flight
     *
     *  Returns the raw IGC file bytes ready for sharing.
     *  Returns an empty array if the flight has no track or the file cannot be read.
     *
     *  @param uuid UUID of the flight to export (with or without braces)
     *  @returns IGC file content, or empty
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToIGC(const QString& uuid) const;

    /*! \brief Generate ForeFlight CSV content for selected flights
     *
     *  Returns the CSV bytes ready for sharing. If @p uuids is empty,
     *  all flights are included.
     *
     *  @param uuids UUIDs of the flights to include; empty means all
     *  @returns CSV content as UTF-8, or empty if no matching flights
     */
    [[nodiscard]] Q_INVOKABLE QByteArray exportToForeFlight(const QStringList& uuids) const;

    /*! \brief Generate JSON content for selected flights
     *
     *  Returns the JSON bytes ready for sharing, in the format produced by
     *  FlightLogExportJSON. If @p uuids is empty, all flights are included.
     *
     *  The export is for the exchange of flight entries, not a backup: it
     *  contains neither the GPS tracks nor the names of the track files.
     *
     *  @param uuids UUIDs of the flights to include; empty means all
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
     *  @returns Empty string on success, a translated error message otherwise
     */
    [[nodiscard]] Q_INVOKABLE QString importFromJSON(const QString& fileName);

    /*! \brief Message that reports the result of an import
     *
     *  For the toast after importFromJSON(). The number is shown in label
     *  form ("Flights imported: 3"), so that the words do not depend on it.
     *
     *  @param count Number of flights that the import added to the log
     *  @returns Translated message
     */
    [[nodiscard]] Q_INVOKABLE static QString importedFlightsMessage(qsizetype count);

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
    void trackRecordingChanged();

    /*! \brief Notifier signal */
    void showCurrentFlightTraceChanged();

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
    // Process position updates — delegates to the FlightDetector
    void onPositionUpdated();

    // Handle detection state change — forwards signal
    void onDetectionStateChanged();

    // Handle auto-detection setting change — manages Android foreground service.
    // userInitiated is true when the user changed the setting, and false for
    // the persisted setting at startup. Only a user-initiated change may show
    // a permission dialog.
    void onAutoFlightDetectionChanged(bool userInitiated);

    // Handle takeoff detected by the FlightDetector
    void onTakeoffDetected(const QString& departureICAO,
                           const QGeoCoordinate& departureCoordinate,
                           const QDateTime& startTime);

    // Handle landing detected by the FlightDetector
    void onLandingDetected(const QString& arrivalICAO,
                           const QGeoCoordinate& arrivalCoordinate,
                           const QDateTime& landingTime,
                           int landingCount);

    // The recorder has created the track file of the flight in progress
    void onTrackFileStarted(const QString& trackFile);

    // Write m_flightInProgressFile, if a flight is in progress
    void saveFlightInProgress();

private:
    Q_DISABLE_COPY_MOVE(FlightLog)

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
    // Returns true on success.
    bool storeFlight(const Flight& flight, QString* error = nullptr);

    // Fill in a coordinate from its ICAO code via the GeoMapProvider, but
    // only if the coordinate isn't already set (e.g. from a real GPS fix)
    static void resolveCoordinates(Flight& flight);

    // Collect the flights matching the given UUID strings, in log order; returns all flights if the list is empty
    [[nodiscard]] auto flightsForUuids(const QStringList& uuids) const -> QList<Flight>;

    // Helper to parse a date+time string to a QDateTime in UTC. Returns an
    // invalid QDateTime unless isValidDate(date) and isValidTime(timeStr).
    static auto parseDateTime(const QString& date, const QString& timeStr) -> QDateTime;

    // The flights of the log (owned by this object). Sole owner of the
    // flight list; this class persists a change before it changes the model.
    FlightLogModel* m_model {nullptr};

    // No flight is in progress any more: clear m_currentFlightUuid and
    // delete m_flightInProgressFile
    void forgetFlightInProgress();

    // At startup: if m_flightInProgressFile says that a flight was in
    // progress when the app ended, and that was less than resumeWindowS ago,
    // take the flight up again. The detector then ends it by its usual rules.
    void resumeFlightInProgress();

    // UUID of the flight currently being recorded, or null if none
    QUuid m_currentFlightUuid;

    // This file exists while a flight is in progress, so that the app can
    // take the flight up again if it ends during the flight, see
    // resumeFlightInProgress(). It holds the UUID of the flight, the landings
    // counted so far, and the time when it was last written. It is written at
    // takeoff, when the detector changes its state, and on every timeout of
    // m_flightInProgressTimer.
    const QString m_flightInProgressFile {QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/flight-in-progress.json"_s};
    QTimer m_flightInProgressTimer;

    // A flight is resumed if the app was last seen alive, with the flight in
    // progress, at most this long ago. If the aircraft has landed while the
    // app was not running, the landing is logged at the restart, so this is
    // also the largest error of that landing time.
    static constexpr qint64 resumeWindowS = 10 * 60;

    // The flight as created at takeoff. Used at landing if it is not in the
    // list because it could not be saved at takeoff, and only if its UUID is
    // m_currentFlightUuid.
    Flight m_takeoffFlight;

    // Flights that are complete, but could not be written to the database
    // at their landing. They are not in the list, or are there as saved at
    // takeoff, without the landing. storeUnsavedFlights() tries again to
    // write them.
    QList<Flight> m_unsavedFlights;

    // Copy of m_unsavedFlights, in the format of the JSON export, so that the
    // flights outlast the end of the app. The file exists only while there
    // are such flights.
    const QString m_unsavedFlightsFile {QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/unsaved-flights.json"_s};

    // Runs storeUnsavedFlights() once a minute while there are unsaved
    // flights
    QTimer m_unsavedFlightsTimer;

    // Keep a flight that could not be written to the database at its landing
    void keepUnsavedFlight(const Flight& flight);

    // Give up the unsaved flight with the given UUID, if there is one. Its
    // track file is not touched.
    void dropUnsavedFlight(const QUuid& uuid);

    // Write m_unsavedFlights to m_unsavedFlightsFile, or delete the file if
    // there are none
    void writeUnsavedFlights();

    // At startup: read m_unsavedFlightsFile and try to store the flights
    void loadUnsavedFlights();

    // Try to write the unsaved flights to the database, without reporting a
    // failure. A flight that is not in the list is added. A flight that is
    // in the list without landing time is completed with its landing. A
    // flight that is in the list with a landing time is given up: the pilot
    // has completed the entry in the meantime.
    void storeUnsavedFlights();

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

    // The flight detector (owned by this object, as its QObject child).
    // Created in the constructor and never replaced, so it is never null.
    FlightDetector* const m_detector;

    // The flight recorder (owned by this object)
    std::unique_ptr<FlightRecorder> m_recorder;

    // The persistent storage backend (owned by this object)
    std::unique_ptr<FlightLogStorage> m_storage;

    // What the platform needs to go on detecting flights while the app is in
    // the background: Android foreground service, permissions, notifications
    // (owned by this object)
    std::unique_ptr<FlightLogBackground> m_background;
};

} // namespace Flightlog
