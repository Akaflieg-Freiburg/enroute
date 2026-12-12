# Flight log review

Review of the flight log: the C++ classes in `src/flightlog`, the QML files
`FlightLogPage.qml` and `FlightLogEntryEditor.qml`, the C++ ↔ QML interface, the
Android service and the overall design.

- Date: 2026-12-04
- Commit: `392af35c4` (branch `feature/cleanup`)
- Line numbers refer to that commit.

## How the findings were checked

- **Read:** all of `src/flightlog`, both QML files, `FlightLogService.java`, and
  the integration points (`main.qml`, `FlightMap.qml`, `ImportManager.qml`,
  `GlobalSettings`, `GlobalObject`, `FileExchange_Abstract`, `DemoRunner`).
- **Probed with a small Qt 6.12.1 program:** SQLite behaviour on a damaged file
  and on a missing directory, `addBindValue()` in a loop, zero-padding of
  negative numbers, ISO date round trip, ordering of invalid `QDateTime`.
- **Checked in git:** which release tags contain the storage code and its
  schema.
- **Ran:** `cmake --build build/claude --target all_qmllint` (FLIGHTLOG=ON).
- **Not done:** the app was not launched, and no flight was replayed. The
  detector findings (7–11) follow from reading the state machine. They have not
  been confirmed with real or simulated position data.

Each finding says whether it is *verified* (probe, git or tool output) or *by
reading*.

## Suggested order of work

1. Findings 1 and 2: they affect builds that are already released.
2. Finding 12: it makes findings 7–11 testable, so that they can be fixed with
   evidence.
3. Findings 3 and 4: user-visible once the flight log is enabled.
4. The rest as time allows.

---

## Bugs and risks

### 1. The schema has shipped, without versioning

- [x] Fixed: builds without the flight log no longer open the database or
  offer the JSON import. The file stores `PRAGMA user_version`; a table
  without flights is dropped and created anew when the version changes.
  The SQLite plug-in is still loaded at startup, because `MBTILES` and
  `VACCollection` use it.

**Verified** (git tags).

`main.qml:1116` and `FlightMap.qml:898` hold `Connections { target: FlightLog }`.
The QML singleton is therefore created at startup in every build, also with
`FLIGHTLOG=OFF`. Its constructor creates `FlightLogStorage`, which opens
`userdata.db` and runs `CREATE TABLE IF NOT EXISTS flights (…)`.

The storage code is in every release from v3.5.0 to v3.5.16, and the column
list in v3.5.0 and v3.5.16 is identical to the current one. So every user of
these releases has a `userdata.db` with an (empty) `flights` table.

The note at `FlightLogStorage.cpp:38-43` says that changing the column list "is
only safe before the schema has shipped", because `SELECT` fails on a column
that an existing table does not have. That window is closed.

**Suggested fix**

- Add `PRAGMA user_version` and a migration step in `openDatabase()` before any
  column is added, removed or renamed.
- Consider not opening the database at all while
  `GlobalSettings::flightLogEnabled()` is false. This also avoids loading the
  SQLite plug-in at startup in release builds.

### 2. Recovery from a damaged database never runs

- [x] Fixed: damage is detected by the SQLite result code of the first failed
  statement, at opening and in `loadAll()`. The directory is created before
  opening. "Has been reset" is only reported after the rename and the new
  database have succeeded.

**Verified** (probe).

`openDatabase()` (`FlightLogStorage.cpp:123-158`) quarantines the file if
`db.open()` fails. The probe shows:

| Case | `open()` | First statement |
| --- | --- | --- |
| File is not an SQLite database | returns `true` | fails: "file is not a database" |
| Directory does not exist | returns `false`: "unable to open database file" | – |

Consequences:

- For a damaged file, `quarantineFile()` is skipped. `CREATE TABLE` fails, the
  user sees "The flight log could not be opened" at every start, and there is
  no way out short of deleting the app data.
- The quarantine does run when the directory is missing or not writable. The
  rename then fails silently, and the user is told that the flight log "has
  been reset" and that the previous data "is no longer available". Nothing was
  lost in that case.

`FlightLogStorage` also relies on another component having created
`AppDataLocation`; it never calls `mkpath` itself. In practice the directory
exists, but the dependency on initialization order is not stated anywhere.

**Suggested fix**

- `QDir().mkpath()` the directory before opening.
- Decide "damaged" by the first failed statement (or `PRAGMA quick_check`), and
  quarantine then.
- Word the message for "cannot open" differently from "was reset".

### 3. An in-progress flight lives only in RAM

- [x] Done.
  - The recorder writes every track point to the IGC file of the flight as it
    is recorded, from the confirmed takeoff on, and the flight entry names the
    file from then on. If the app dies, the entry without landing time keeps
    the track up to the last recorded point. The track is still kept in RAM as
    well, so this does not bound the memory of long flights.
  - While a flight is in progress, the file `flight-in-progress.json` in the
    app's data directory holds its UUID, the landings counted so far and the
    time it was last written (at takeoff, at every change of the detector's
    state, and once a minute). At startup, if that time is at most 10 minutes
    ago, the detector resumes in the `InFlight` state and the recorder appends
    to the same track file; the usual rules then end the flight. If the
    aircraft has landed in the meantime, the landing is logged at the restart,
    so up to 10 minutes late. An older file is deleted, and the entry stays
    without landing time for the pilot to complete.
  - On Android, the sticky restart of `FlightLogService` still only posts a
    notification; the flight is resumed when the pilot reopens the app.
  - Switching detection off during a flight now keeps the track written so
    far with the entry. Before, the track was discarded.

**By reading.**

`m_currentFlightUuid`, `m_takeoffFlight`, the detector state and the whole
track (`FlightRecorder::m_track`) are kept in memory until the landing. If the
process dies in flight (Android kills it, a crash, an empty battery, the user
swipes the app away):

- The log keeps the entry written at takeoff, without landing time.
- The track is lost completely.
- After a restart the detector is `Idle`. It only detects a new takeoff below
  500 ft above an airfield within 5 km (`AirplaneFlightDetector.cpp:59-70`), so
  the rest of the flight and its landing are not logged.

`FlightLogService.java:107-123` already treats process death as a real case
(sticky restart with a null intent), but it only posts a notification.

**Suggested fix**

- Append B-records to the IGC file as they are recorded. IGC is a line format,
  so this is cheap, and it also bounds the RAM used by long flights.
- Persist which flight is in progress (the entry without landing time may be
  enough). At startup, resume it if it is recent and the position says the
  device is airborne; otherwise leave it for the user to complete.

### 4. A stale trace stays on the map after an aborted takeoff phase

- [x] Done. `FlightLog::onDetectionStateChanged()` clears the recorder whenever
  the detector returns to `Idle`. In addition, the live trace is shown only
  from the confirmed takeoff on, and then includes the takeoff roll; a takeoff
  phase that ends without a takeoff does not show a line at all. The recorder
  still learns the detector's state by polling, see finding 15.

**By reading.**

In `FlightRecorder::processPositionUpdate()` (`FlightRecorder.cpp:94-122`) the
track is cleared only on entry into `TakeoffPhase`. On `TakeoffPhase → Idle`
(takeoff aborted, or 60 s without altitude gain) nothing is cleared and no
signal is emitted; the class comment says the track "is discarded on next
cycle".

`FlightLog::displayedTrackPath()` (`FlightLog.cpp:819-835`) returns
`m_recorder->trackGeoPath()` whenever no saved track is selected and both
settings are on. So the points recorded during the aborted takeoff phase stay
visible on the map until the next takeoff phase starts. A fast taxi, an aborted
takeoff or a drive past an airfield leaves a short blue line.

**Suggested fix:** clear the track and emit `trackGeoPathChanged()` when the
detector returns to `Idle` without a takeoff. See also finding 15.

### 5. The saved track is shown after landing, whatever the trace setting

- [x] Done. At the landing, the saved track is put on the map only if "Show
  live flight trace on map" is on. With the setting off, no line appears; the
  track is saved as before and can be shown from the flight log page.

**By reading.**

`onLandingDetected()` (`FlightLog.cpp:1027-1031`) sets `m_displayedTrackPath`
and `m_displayedTrackFile` whenever the track was saved. A user who switched
"Show live flight trace on map" off still gets the complete track on the map
after landing, and has to hide it from the flight log page.

**Suggested fix:** show the saved track only if `showCurrentFlightTrace()` is
true, or decide that this is intended and document it.

### 6. A database failure at landing leaves loose ends

- [x] Done, but not as suggested below: the track file is kept. A flight that
  cannot be stored at its landing is kept in memory and in
  `unsaved-flights.json`, and the app tries again once a minute and at the next
  start. The track is put on the map only if the list has the flight with that
  track file.

**By reading.** Only reachable when the database write fails.

In `onLandingDetected()` (`FlightLog.cpp:1024-1047`) the IGC file is written
first and the flight is stored afterwards. If `upsert()` fails (or `addFlight()`
in the branch for a flight that could not be saved at takeoff):

- The IGC file stays on disk, and no flight references it.
- `m_displayedTrackFile` names a file that no flight in the model has.
  `displayedTrackUuid()` then returns an empty string while the track is on the
  map, so "Hide Track from Map" (`FlightLogPage.qml:346-355`) is disabled.
- In the `addFlight()` branch the flight is lost altogether.

**Suggested fix:** on failure, remove the file again and do not set the
displayed track; keep the completed flight in `m_takeoffFlight` for a retry.

---

## Detector (`AirplaneFlightDetector.cpp`)

All findings in this section are **by reading**. None was tested with position
data; finding 12 proposes how to make that possible.

### 7. False takeoffs on the road

- [x] Done. Where the height above the terrain is known, a takeoff is confirmed
  only if the fix is more than 200 ft above the terrain and more than 200 ft
  above the airfield. Without terrain data the old rule applies. The car still
  enters the takeoff phase and falls back to idle every 60 s, as any car near
  an airfield does; no flight and no notification result.

`Idle → TakeoffPhase` needs ground speed above the takeoff speed, an airfield
within 5 km, and an altitude of at most 500 ft above the *airfield's elevation*
(lines 48-82). `TakeoffPhase → InFlight` needs more than 200 ft above the
airfield's elevation (lines 94-102). Terrain is not consulted.

A car within 5 km of an airfield, faster than the takeoff speed (50 km/h if the
aircraft has no minimum speed), on a road that lies 200–500 ft above the field
passes both tests on consecutive fixes. The result is a "Takeoff Detected"
notification and a bogus flight, which ends when the car is slower than the
takeoff speed for 60 s (the outlanding rule).

**Suggested fix:** when terrain data is available, also require
`trueAltitudeAGL()` above a threshold to confirm the takeoff.

### 8. The outlanding time is at least 60 s late and uses the wall clock

- [x] Done. `endFlight()` takes the landing time and position since finding 12.
  The outlanding rule now passes the time of the first fix that was slow and
  near the ground. The position stays that of the confirming fix, as on the
  airfield path.

The outlanding rule (lines 116-128) notes the first fix with low speed near the
ground in `m_lowSpeedEntryTime` and, 60 s later, calls `endFlight()` (line 123).
`endFlight()` stamps `QDateTime::currentDateTimeUtc()` (line 231) and reads the
position from `PositionProvider` instead of using the fix it was called for.

The airfield path does this correctly: it uses `m_landingPhaseEntryTime`
(line 179) and `info`.

**Suggested fix:** give `endFlight()` the landing time and position as
arguments. Pass `m_lowSpeedEntryTime` from the outlanding rule and "now" from
the button. Using fix timestamps throughout also makes replay possible.

### 9. A touch-and-go has three possible outcomes

- [x] Done. Decision: pattern work gives one flight with n landings. In the
  landing phase, the flight ends only when the aircraft has not been faster
  than the takeoff speed for 60 s; a fix without ground speed counts as slow.
  A slow roll no longer ends the flight, and the 60 s timeout since the start
  of the landing phase is gone. The landing phase also ends, and the flight
  goes on, when the aircraft leaves the 5 km around the airfield. The landing
  is therefore reported 60 s after the aircraft slows down; the logged landing
  time is still the start of the landing phase. An aircraft that is slow for
  more than 60 s and takes off again (taxi-back) still gives two flights.

In `LandingPhase` (lines 174-219) the landing is confirmed if the speed is
below the takeoff speed **or** 60 s have passed since entry (lines 176-177).
The go-around test comes after that. Depending on timing, a touch-and-go gives:

1. One fix below the takeoff speed during the roll: the flight ends, and the
   climb-out starts a new flight.
2. More than 60 s between descending through 100 ft and climbing through
   200 ft above the field: the flight ends through the timeout, at flying
   speed, and a new flight starts at once.
3. Otherwise: the same flight continues with `m_landingCount` increased.

The class documentation (`AirplaneFlightDetector.h:50-52`) describes a fourth
behaviour: "ends the current flight leg and starts a new one from the
touch-and-go airport".

**To decide:** what should pattern work produce, one flight with n landings or
n flights? Then make the timeout path and the low-speed path agree with it. The
timeout should probably not confirm a landing while the speed is above the
takeoff speed.

### 10. A go-around counts as a landing

- [x] Done. Decision: do not count without evidence. A landing phase that ends
  with the flight going on adds a landing only if one of its fixes had a
  ground speed below the takeoff speed. A go-around, a low pass and a flight
  past the airfield are no longer counted. A touch-and-go whose roll stays
  above the takeoff speed is not counted either. How often that happens
  depends on the takeoff speed, see finding 11; the same holds for a
  go-around into a headwind strong enough to bring the ground speed below it,
  which is still counted.

Line 211 increments the landing count when the aircraft climbs out of the
landing phase. The comment calls this an "intentional conservative design".
For currency rules (for instance landings in the last 90 days) logging a
landing that did not happen is the unsafe direction.

**To decide:** do not count, or count and mark the entry for the pilot to
confirm.

### 11. Ground speed is compared with the aircraft's minimum speed

- [x] Done. The detector gets the minimum speed of the aircraft
  (`FlightDetector::Input::minimumSpeed`) and derives two ground speeds from
  it. The moving speed, half the minimum speed, is used to start the takeoff
  phase, for the outlanding rule and for the full stop; the takeoff phase is
  aborted below half of it. The touchdown speed, the minimum speed itself, is
  used for the evidence of a touchdown (finding 10). For an aircraft without
  minimum speed, both are 50 km/h, as before. The factor one half is a choice,
  not a measured value. A go-around into a headwind that brings the ground
  speed below the minimum speed is still counted as a landing.

`takeoffSpeed()` returns the aircraft's minimum speed, which is an airspeed,
and compares it with ground speed. A slow aircraft that takes off into a strong
headwind may not reach that ground speed below 500 ft above the field, and the
flight is then never detected. The outlanding rule already acknowledges the
same effect for gliders.

**Suggested fix:** use a fraction of the minimum speed for the takeoff test, or
use the wind estimate if the app has one.

### Smaller points

- [x] An airfield without elevation: the "already well above the airfield"
  test is skipped (lines 66-70), `m_pendingDepartureElevation` is not finite,
  the takeoff can never be confirmed, and the state flips between `Idle` and
  `TakeoffPhase` every 60 s.
  Done: the detector ignores an airfield without elevation. The app never
  hands it one: `Waypoint::isValid()` rejects an airfield without `ELE`, and
  the lookup in `FlightLog` returns nothing for an invalid waypoint.
- [x] `detectionStateChanged()` is emitted before `takeoffDetected()` and
  `landingDetected()`, so a QML binding on the state runs before the model is
  updated.
  Done: `takeoffDetected()` and `landingDetected()` are emitted first. No
  binding or handler depended on the old order.

---

## Overall design

### 12. Make the detector a pure state machine, and test it by replay

- [x] Done, except replay of IGC files. The detector gets each fix as
  `FlightDetector::Input` and finds airfields through a function that
  `FlightLog` supplies; it no longer reads the clock, `GlobalObject` or
  `FlightLog`. `tests/tst_AirplaneFlightDetector.cpp` drives it with constructed
  flights (`ctest`). The tests for findings 7–11 state the
  behaviour that was decided and pass. Replay of recorded IGC files is not
  implemented: there are no recordings from an independent logger yet, and
  `trackFromIGC()` is still part of `FlightRecorder`.

The detector reads `GlobalObject::navigator()`, `GlobalObject::positionProvider()`
and `FlightLog::nearestAirfield()`. It cannot run outside the full app.

If each update received its inputs as arguments (timestamp, coordinate, ground
speed, altitude AMSL and AGL, nearest airfield with name, elevation and
distance, takeoff speed), the state machine would be a function of its inputs.
Recorded IGC files could then be replayed through it; `trackFromIGC()` already
exists.

The project has no test target. The flight log has a lot of pure logic that
suits unit tests: the detector, `createFlight()` and its day placement,
`applyEdits()`, IGC writing and parsing, the CSV and JSON exporters. Findings
7–11 are of the kind that a replay test finds.

### 13. The detector abstraction is half-built

- [x] Done. Decision: remove the base class. `AirplaneFlightDetector` is folded
  into `FlightDetector`, which is now the one, concrete detector
  (`FlightDetector.h/.cpp`, `tests/tst_FlightDetector.cpp`). `FlightLog`
  creates it in its initialiser list, the pointer is `const`, and the null
  checks are gone. Other parts of this review still use the old file names.

`FlightLog.h:44-53` documents a detector that "can be swapped at runtime".
There is one implementation and no setter. `FlightLog::currentAirfield()`
(`FlightLog.cpp:662`) calls `AirplaneFlightDetector::takeoffSpeed()` directly,
and `m_detector` is checked for null in about ten places although it is never
null after the constructor.

Either finish the abstraction (setter, no direct use of the subclass) or remove
the base class and the null checks until a second detector exists.

### 14. `FlightLog` does too much

- [x] Done, in three extractions.
  - The platform background code is in the class `FlightLogBackground`
    (`src/flightlog`), and `FlightLog` has no `#ifdef` left. Its texts keep
    the translation context of `FlightLog`.
  - The recording session is in the class `FlightSession`: the detector, the
    flight in progress with its note file, and the flights that could not be
    stored at their landing. It gets what it needs from the app through the
    interface `FlightSession::Host`, which `FlightLog` implements, and has no
    user-visible texts. `FlightLog` keeps the model, the database, the
    displayed track, import and export. `FlightRecorder` no longer uses the
    app's position type. Both classes are tested in
    `tests/tst_FlightSession.cpp`. `FlightLog::storeFlight()` replaces six
    places that each wrote a flight to the database and then to the list.
  - The editing helpers are in the class `FlightEdit`, see finding 20.

`FlightLog.cpp` has 1240 lines and holds: CRUD on the log, the wiring of
detector and recorder, the state of the displayed track, import and export,
parsing and validation of user input, the Android foreground service with its
permission flow, iOS notifications, and the no-GPS timer.

Natural extractions:

- The platform background code (service, permissions, notifications, no-GPS
  timer) into its own class, possibly under `src/platform`.
- The editing helpers (`createFlight()`, `applyEdits()`, `isValidDate()`,
  `isValidTime()`, `normalizedTime()`) into `Flight` or an editor class, see
  finding 20.
- The recording session (detector, recorder, `m_currentFlightUuid`,
  `m_takeoffFlight`) into one object, which is also where finding 3 would be
  solved.

### 15. The recorder mirrors the detector's state by polling

- [x] Done. `processPositionUpdate(state, …)` is replaced by `addFix(…)`, which
  `FlightLog` calls while the detector is not idle. The recorder has no copy
  of the state and no longer includes `FlightDetector.h`. The order "recorder
  before detector" is kept, as a choice that only decides which boundary fix
  is in the track. One visible change: no extra track point right after a
  touch-and-go.

`FlightRecorder` gets the detection state with every position and keeps
`m_previousState` to find transitions. This is why `onPositionUpdated()` must
call the recorder before the detector (`FlightLog.cpp:1095-1104`), and it is
the cause of finding 4.

Explicit calls from `FlightLog` (`start()`, `addFix()`, `finish()`, `discard()`)
would remove the second state machine.

### 16. The displayed track is identified by file name

- [x] Done in part, by decision: `FlightLog` stores the UUID of the flight
  whose saved track is displayed (`m_displayedTrackUuid`), and
  `displayedTrackUuid()` no longer searches the model. The track files keep
  their names: nothing computes the name of an existing track again, the
  flight carries its file name, and exports use `suggestedFilename()`.

`m_displayedTrackFile` holds a file name, and `displayedTrackUuid()`
(`FlightLog.cpp:225-238`) searches the model for the flight with that file.
Track files are named by start time (`FlightRecorder.cpp:157-160`), and the
name does not follow when the start time is edited.

Naming the file `<uuid>.igc` and storing the UUID of the displayed flight
removes the search, the dependence on the start time, and one of the loose ends
of finding 6.

### 17. Android: the service and its wake lock run whenever detection is on

- [x] Done, by decision: the service is stopped when the app has been in the
  background for two hours without a flight in progress
  (`FlightLogBackground`, `backgroundLimit`). The clock starts from zero when
  the app comes to the front and when a flight ends; the service is never
  stopped during a flight. A notification without sound tells the pilot that
  detection is paused, and opening the app resumes it. The price: a takeoff is
  not detected if the app has not been in front for more than two hours before
  it.
  - To do when the flight log gets its manual page: describe the two-hour
    limit there.
  - Not measured: how much battery the service costs per hour.

`FlightLogService` is started when automatic flight detection is enabled, not
when a flight starts. It holds a partial wake lock without timeout
(`FlightLogService.java:181-191`) and requests a Wi-Fi network. With the app in
the background, GPS and CPU stay awake until the process ends, for instance
overnight after a flight.

**To decide:** accept and tell the user, or stop the service after some time on
the ground in the background.

### 18. The JSON export is not a backup

- [x] Done. Decision: the JSON export is an exchange format for flight
  entries, not a backup; tracks stay out.
  - The export no longer names track files. The format still can, because
    `unsaved-flights.json` (finding 6) needs it.
  - A file of a later version is refused with a message of its own.
  - An entry without valid `uuid` gets a UUID computed from its content, so a
    second import does not duplicate it.
  - A flight log without flights is no longer reported as invalid.
  - `FlightLogExportJSON` has unit tests (`tests/tst_FlightLogExportJSON.cpp`).
  - To do when the flight log gets its manual page: say there that the JSON
    export does not contain the GPS tracks.

- Tracks are not part of the export, so they are lost when the log is moved to
  another device.
- `trackFile` is still written (`FlightLogExportJSON.cpp:67-69`), and
  `importFromJSON()` discards it.
- `version` is written but not checked on import
  (`FlightLogExportJSON.cpp:141-156`); a file of a later version would be read
  as version 1.
- An entry without `uuid` gets a new one on every import, so importing the same
  file twice duplicates it.
- A valid file with zero flights is reported as "does not contain a valid
  flight log".

### 19. The three remove paths repeat the same block

- [x] Done in part, by decision: `removeFlight(uuid)` is
  `removeFlights({uuid})`, and `FlightLogStorage::remove()`, which then had no
  caller, is gone. `clearFlights()` stays on its own: it also removes what is
  not in the list (a flight in progress that could not be saved at takeoff,
  landings waiting to be saved) and resets the model in one step.

`removeFlight()`, `removeFlights()` and `clearFlights()`
(`FlightLog.cpp:312-426`) each repeat: hide the displayed track, reset the
detector if the in-progress flight is affected, clear the recorder, remove the
track file. `removeFlight(uuid)` can be `removeFlights({uuid})`, with one
helper for the side effects.

---

## C++ ↔ QML interface

### 20. `createFlight()` takes ten positional strings

- [x] Done.
  - The rules of the editor are in the class `FlightEdit` (`src/flightlog`):
    the texts of the fields, the flight that they stand for, the errors and
    the warnings. It does not use other parts of the app and is tested in
    `tests/tst_FlightEdit.cpp`. The QML type `FlightEditor` puts it in front
    of the dialog and adds the clock, the coordinates from the maps and the
    texts of the errors and warnings.
  - `createFlight()`, `applyEdits()`, `isValidDate()`, `isValidTime()` and
    `normalizedTime()` are gone from the `FlightLog` singleton, and with them
    the validation in JavaScript and the re-creation of the binding with
    `Qt.binding`. The page opens the dialog with `edit(flight)` or
    `addFlight(departure, arrival, callsign)`. `updateFlight()` stores the
    flight that the editor delivers and no longer applies the edits a second
    time.
  - The defect is fixed by a rule, not by a date for each time. A time stays
    as it is stored while the user touches neither its field nor a field that
    decides about its day: the date and the takeoff time for all times, and
    the landing time for the on-block time. A field is touched once its text
    has differed from the text that the dialog showed at first. The time of
    a touched field is placed around the takeoff as before, so that clearing
    a field and typing the time again repairs an entry. The price: typing a
    character and deleting it also counts as touching.
  - The editor now shows times that it could not show before, so it has four
    more warnings, for stored times in the wrong order: off-block after
    takeoff, landing before takeoff, on-block before landing, on-block before
    takeoff.
  - To do when the flight log gets its manual page: say that the editor
    leaves alone what the user does not touch, and that a time is moved to
    the day of the takeoff by typing it again.

`createFlight()` (`FlightLog.cpp:523-568`) is called with ten string arguments,
for instance `createFlight(departure, nearestAD, "", "", "", "", "", "", acName, "")`
at `FlightLogPage.qml:924`.

Times cross the boundary four times: QML `Date` → "HH:mm" string → C++ parse →
`QDateTime` → QML `Date` → `getUTCHours()`. The editor therefore cannot
represent every stored state. Example: an imported flight whose landing is more
than a day after the takeoff, or before it. Editing only its pilot name moves
the landing, because the edited time no longer equals the stored one and
`keepSeconds()` does not apply.

A small C++ editor object would help: properties for the fields, plus `errors`,
`warnings` and `preview`. It would

- move the validation in `FlightLogEntryEditor.qml:57-110` into code that can
  be tested,
- replace `isValidDate()`, `isValidTime()`, `normalizedTime()`, `createFlight()`
  and `applyEdits()` as invokables on the singleton,
- remove the re-creation of the binding with `Qt.binding` at
  `FlightLogEntryEditor.qml:127-133`, because the object can listen to
  `GeoMapProvider::waypointsChanged` itself.

### 21. The import count is computed by diffing `FlightLog.count`

- [x] Done.
  - `importFromJSON()` returns a value of the new type
    `FlightLogImportResult`, with `error`, `count` and `message`. The message
    is the text for the toast; it is written in `FlightLog.cpp`, so that the
    existing translations still apply. `importedFlightsMessage()` and the
    subtraction of `FlightLog.count` are gone.
  - There is one import path. The desktop file dialog of the page hands the
    file to `FileExchange.processFileOpenRequest()`, as the other pages do,
    and `ImportManager` is the only caller of `importFromJSON()`. On the
    desktop the user now sees the question "Import Flight Log?" before the
    import, and errors appear in the dialog "Data Import Error". A file that
    is not a flight log is handled as the kind of file that it is.
  - Found by the test: a flight log written on a single line was offered as a
    waypoint library, because a text file of a single line counts as a CUP
    file without waypoints. This held for files that another app sends and
    would now have held for the page too. The check for flight logs in
    `FileExchange_Abstract::processFileOpenRequest()` therefore comes before
    the check for CUP files.
  - Left as it is: any other text file of a single line is still offered as a
    waypoint library, and a file that cannot be read is reported as "file
    type cannot be recognized", without the reason.

`importFromJSON()` returns an error string. The number of imported flights is
`FlightLog.count` after minus before, in two places
(`FlightLogPage.qml:332-338`, `ImportManager.qml:543-550`), and
`importedFlightsMessage()` exists only to phrase that number.

Return the count (or a result with count and error) from the import. The
desktop file dialog on the page could also hand the file to `ImportManager`, so
that there is one import path.

### 22. Two of three settings are forwarded from `GlobalSettings`

- [x] Done.
  - `GlobalSettings` is the home of the three settings. The page binds all
    three to it, and `FlightLog` reads them there.
  - The properties `trackRecording` and `showCurrentFlightTrace` of
    `FlightLog` are gone, with their getters, setters and signals. Their
    description moved to the properties of `GlobalSettings`.
  - `FlightLog` still listens to the two settings, because they decide
    whether the map shows the live track: a change emits
    `displayedTrackPathChanged()`.

`trackRecording` and `showCurrentFlightTrace` are stored in `GlobalSettings`
and forwarded by `FlightLog` (`FlightLog.cpp:158-167` and `275-309`). The page
binds `autoFlightDetection` to `GlobalSettings` directly and the other two to
`FlightLog` (`FlightLogPage.qml:211-241`).

Pick one home for the three settings. Binding to `GlobalSettings` directly
removes about 40 lines.

### 23. `updateFlight(uuid, flight)` always gets the flight's own UUID

- [x] Done.
  - `FlightLog.save(flight)` replaces the flight of the log that has the
    UUID of the given flight, or adds the flight if the log has none.
    `addFlight()` and `updateFlight()` are gone. The smoke test saves its two
    flights with `save()`.
  - The page has one editor dialog. Its property `isNewFlight` tells whether
    it was opened with `addFlight()` or with `edit()`; the page chooses the
    title and the toast by it.
  - Found by the test: the dialog did not start at the top. It gave the focus
    back to the field that had it when the dialog was used last, and scrolled
    to that field. With two dialogs this carried over from one edit to the
    next and from one new flight to the next; with one dialog it would also
    have carried over between the two. The dialog now sets the focus when it
    opens, before it scrolls to the top.
  - Left as it is: a second press of OK that arrives while the dialog closes
    saves the flight again, with the same content, and shows the toast twice.
    This was so for an edited flight and now holds for a new flight too.

The only caller passes `edited.uuidString` and `edited`
(`FlightLogPage.qml:1051`). A single `save(flight)` that inserts or updates by
UUID would replace `addFlight()` and `updateFlight()` for the UI, and one
editor instance could replace the two at `FlightLogPage.qml:1044-1069`. Both
are created with the page.

### 24. One signal notifies the live path and `displayedTrackUuid`

- [x] Done with finding 16: `displayedTrackUuid` has its own notifier,
  `displayedTrackUuidChanged()`, emitted only when the UUID changes. In a test
  flight it fired once, at the landing, where it fired 21 times before.

`displayedTrackUuid` uses `displayedTrackPathChanged` as its notifier
(`FlightLog.h:123`). That signal is emitted for every recorded point of the
live track, so every binding on the UUID runs again each time. The cost is
small; a separate signal is cleaner.

### Smaller points

- [x] UUIDs cross the boundary as strings "with or without braces", and
  `Flight` has both `uuid` and `uuidString` for that reason. Invokables that
  take `QUuid` would avoid the conversion, except for the selection keys.
  - Done differently: the string stays, and `uuid` is no longer a property
    of `Flight` in QML. No QML code read it. QML has no type for a UUID: a
    `QUuid` arrives there as an object, so invokables with `QUuid` would add
    a second form of the identity next to the strings of the selection, the
    model and `displayedTrackUuid`. `uuidString` is now the one identity of a
    flight in QML; the C++ getter `uuid()` stays.
- [x] `takeoffDetected(QString)` and `landingDetected(QString)` carry a
  formatted "HH:mm" string. A `QDateTime` would leave the format to the UI.
  - Left as it is. The only receiver in QML is the toast in `main.qml`. It
    would have to format a UTC time in JavaScript, because `Qt.formatTime()`
    uses local time, and the C++ side needs the same string for the system
    notification.
- [x] `exportToForeFlight()` and `exportToJSON()` treat an empty list as "all
  flights". The UI guards against an empty selection
  (`SelectionActionButton` is disabled), but the convention is easy to trip
  over.
  - Done. With a list, both functions export the flights of the list, and an
    empty list gives no data. Without argument they export the whole log. The
    page asks for the whole log outside selection mode and for the selected
    flights in selection mode. Selection mode stays active when the last
    flight is deselected; an export then says "No data to export."
- [x] `Flight` exposes `trackFile`, an internal file name, to QML; `hasTrack`
  is all the UI needs.
  - Done. `trackFile` is no longer a property; the C++ getter stays.
- [x] `Q_INVOKABLE` on `Flight::operator==` (`Flight.h:380`) is not needed.
  - Done. QML compares flights as before; the test assigned equal and
    different flights to a property. Eight other value types of the app
    (`Waypoint`, `Aircraft`, `NOTAM` and others) still have `Q_INVOKABLE` on
    their comparison; they are outside this review.

---

## QML

### 25. The delegate formats dates and day offsets in JavaScript

- [x] Done.
  - `Flight::timeSummary()` gives the line with date and times, as in
    "2026-11-25   23:30 – 00:30⁺¹ UTC", or an empty string if the takeoff
    time is unknown. The delegate shows it, or "No time data". That text
    stays in the page, so its translations are kept.
  - The function is defined in `Flight.h`, not in `Flight.cpp`: the unit tests
    cannot compile `Flight.cpp`, which needs `Navigation::Aircraft`. The new
    test `tst_Flight` covers it.
  - The editor is left as it is. Since finding 20 the day offset comes from
    C++ (`flightEditTime.dayOffset`), and `utcTime()` is gone. What remains
    there formats a date in the user's locale and chooses the long or the
    short marker by the width of the field.

`FlightLogPage.qml:625-652` builds the date, the times and the superscript day
count in about 30 lines of JavaScript per delegate. The editor repeats the day
offset (`FlightLogEntryEditor.qml:249-255`) and the UTC formatting
(`utcTime()`, lines 136-141). This belongs on the `flight` gadget, next to
`calculatedValues()`.

### 26. The format menus exist six times

- [x] Done.
  - The new component `ExportFormatMenu` (`src/qml/items`) lists the
    formats of its property `formats` and emits `chosen(format)`. It serves
    as a submenu and as a menu of its own. `igcEnabled` greys out
    "… to IGC file" for a flight without a track.
  - The texts keep the translation context `FlightLogPage`
    (`qsTranslate`), so the existing translations still apply.
  - The rows call the new page functions `shareFlight()` and
    `saveFlight()`, the counterparts of `shareFlights()` and
    `saveFlights()` for a single flight.
  - Checked on the desktop against the old code, by a driver that opens all
    menus and chooses every entry: same entries, enabled states, sizes,
    German texts, dialogs, toasts, selection handling and exported files.
    Checked in the Android emulator: share and save from the header, the
    selection and the rows, IGC greyed out without a track, Back closes
    only the submenu.

The entries "… to ForeFlight CSV file", "… to Flight Log JSON file" and
"… to IGC file" appear in six menus: header share and save (lines 246-296),
selection share and save (385-439), row share and save (767-843). One small
component with a list of formats and a `chosen(format)` signal would replace
them.

### 27. Editing is silently disabled while detection is not idle

- [x] Done.
  - Only the flight in progress is locked, from the confirmed takeoff to
    the landing. `FlightSession` emits `flightInProgressChanged()`, and
    `FlightLog` passes the flight on as `flightInProgressUuid`. The other
    flights can be edited during a flight, as flights can be added; during
    the takeoff phase no flight is locked.
  - A tap on the flight in progress shows a toast, "The flight in progress
    can be edited after landing.", and the status line above the list says
    the same. "Delete IGC Track…" is disabled for that flight, instead of
    failing silently.
  - Removing the flight in progress (row menu, swipe, selection) and
    clearing the log during a flight have their own confirmation text: the
    recording stops.
  - New test `tst_FlightSession::flightInProgressIsAnnounced`.
  - Checked on the desktop with simulated flights (takeoff, landing, "End
    Flight", removal of the flight, of a selection with it, clearing the
    log) and in the Android emulator (takeoff, all dialogs, landing).
  - Observed: after the flight in progress is removed, or ended by hand,
    while the aircraft is still fast and below 500 ft above an airfield
    within 5 km, the detector starts a new flight in the air (see finding
    7 for the takeoff rule). The dialogs therefore say only that the
    recording stops, not that the rest of the flight goes unlogged.

With `canEditFlights` false (`FlightLogPage.qml:66`) the edit button
disappears and a tap on a row does nothing, without explanation. This applies
to all flights, not only the one in progress, and also during `TakeoffPhase`.

Removing the in-progress flight is still possible. It resets the detector, so
the rest of the flight is not logged, and the confirmation dialog does not say
so.

**Suggested fix:** a toast that explains why editing is off; a different
confirmation text for the flight in progress.

### Smaller points

- [x] The `Save…` submenu is removed imperatively on platforms other than
  Android (`Component.onCompleted`, lines 209 and 751).
  - Kept as it is. The same line, with the same comment, removes the
    `Save…` submenu on three other pages (`WaypointLibraryPage`,
    `FlightRouteLibrary`, `FlightRouteEditor`), so it is the idiom of the app.
    Qt Quick Controls cannot hide a submenu declaratively: `Menu` offers only
    `removeMenu()`, `takeMenu()` and `insertMenu()`, also in Qt 6.12, and the
    app supports Qt 6.9 and later. An `Instantiator` would still insert the
    menu imperatively, at a fixed index, with more code. The line runs once
    at creation, and nothing else refers to the removed menu.
- [x] The editor uses the literal colour `"red"` in several places.
  - Done. `Global.errorColor` is the colour of invalid input and of error
    messages: Red 800 by day, Red 200 at night. Plain red had a contrast of
    4.0:1 on the white dialog and 2.5:1 on the dark dialog surface (#424242);
    the new colours have 5.6:1 and 4.7:1. The flight editor uses it in all
    five places, and so do `ElevationInput` and `DegreeInput` (the waypoint
    editor), which marked invalid input with plain red as well. The red/green
    position indicator in `main.qml` is a status colour and stays.
- [x] If `updateFlight()` returns false because the flight no longer exists,
  the editor stays open without a message (`FlightLogPage.qml:1049-1055`).
  - Obsolete since finding 23. The editor calls `FlightLog.save()`, which
    adds the flight if the log has none with its UUID, so a missing flight
    is no longer a failure. `save()` fails only if the database refuses the
    flight; `FlightLogStorage` then emits `saveError()`, `main.qml` shows the
    "Flight log error" dialog, and the editor stays open behind it with the
    input of the user (tested with finding 23). A flight cannot disappear
    while the editor is open: the editor is modal, the flight in progress
    cannot be edited (finding 27), and an import only adds or replaces
    flights. If an import replaces the flight being edited, OK overwrites
    the imported version; the edit of the user wins.
- [x] The airfield fields accept any text. An unknown code gives a flight
  without coordinates and without distance, and no warning says so.
  - Obsolete: this is the wanted behaviour. A flight may start or end at a
    place that is not an airfield in the maps, for instance an outlanding
    field in the Czech Republic, where pilots can land anywhere.

---

## Minor

- [x] **IGC, A-record:** `AXXENROUTE` (`FlightRecorder.cpp:236`) parses as
  manufacturer "XXE". The convention for loggers that are not IGC-approved is
  `AXXX` followed by an identifier.
  - Done: the A-record is `AXXXENR`, manufacturer code `XXX` and the fixed
    serial number `ENR`.
- [x] **IGC, fix validity:** every B-record is flagged `A` (3D fix), also when
  the GPS altitude is missing and written as 0 (`FlightRecorder.cpp:279-295`).
  It should be `V` then.
  - Done: a point without GPS altitude is written with `V` and altitude
    `00000`, and read back as a point without altitude.
- [x] **IGC, midnight:** `trackFromIGC()` gives every fix the date of the
  header, so timestamps go backwards for a flight that passes midnight UTC.
  The timestamps are not used at present; only the coordinates are.
  - Done. Since finding 3 the timestamps are used: a resumed flight takes the
    time of its last recorded point from the file. `trackFromIGC()` now puts
    a fix on the next day when the time of day steps back by more than twelve
    hours; a smaller step back is not a new day.
  - The date of the file now comes before the date that the caller hands in.
    The caller's date is the takeoff date of the log entry, which the user can
    edit; it is used only for a file without valid date record.
  - `toIGC()` writes the date of the first fix into the header, as the IGC
    specification asks for, and no longer the date of the takeoff. The two
    differ for a takeoff in the last seconds before midnight UTC.
- [x] **IGC, headers:** they are written once at landing. Later edits of pilot,
  callsign or date do not reach the file.
  - Since finding 3 the header is written at the takeoff, when the flight has
    no pilot yet, so no track file ever named a pilot.
  - Done, at the export: `FlightRecorder::exportToIGC()` writes the header
    anew from the log entry as it is now, and copies the B-records of the
    track file as they are. The track file itself is not changed. The date in
    the header stays the one of the track file, because the times of the fixes
    count from it; it does not follow an edit of the takeoff time.
  - A line of the track file that is not a complete B-record is left out of
    the export. An export without any fix is empty, which the page reports as
    "Track data could not be read."
  - Pilot name and callsign are written on one line each: control characters,
    line breaks among them, become spaces. Letters outside ASCII are written
    as UTF-8, as before; the IGC specification allows ASCII only, and it was
    not checked which tools accept UTF-8.
  - Also changed in the header: the date record has the form
    `HFDTEDATE:DDMMYY`, which the specification uses since 2015 (the reader
    takes both forms), and the record `HFDTM100GPSDATUM:WGS-1984` is new.
- [x] **IGC, coordinates:** found while writing the tests for the items above.
  `bRecord()` cut off the fraction of the minutes instead of rounding it, so
  that 8°00.005' was written as `0800004N`. Every point was moved towards the
  equator and the prime meridian, by up to 1.85 m.
  - Done: the angle is rounded as a whole to a thousandth of a minute, so that
    59.9996' becomes one degree more and never `60000`.
- [x] **IGC, lines that are not B-records:** found with the tests as well. A
  line that starts with `B` and is long enough was read as a fix whatever it
  held, with zero for every field that is not a number: a point at 0°N 0°E.
  - Done: reader and export take a line as a B-record only if it has the fixed
    format. Fields that other recorders add after the GPS altitude are still
    accepted.
- [x] **Track file:** `saveTrack()` uses `QFile` and does not check `close()`
  (`FlightRecorder.cpp:163-172`). `QSaveFile` would make the write atomic.
  - Done with finding 3: `saveTrack()` uses `QSaveFile` when it has to write
    the whole track. In the usual case the track is in its file already,
    written and flushed point by point.
- [x] **Track cap:** at 100,000 points recording stops silently
  (`FlightRecorder.cpp:82-84`).
  - Left as it is: the cap cannot be reached. The detector ends a flight after
    18 hours. At one point per 10 s that is 6,480 points, and at one point per
    300 m and 300 kt about 32,000.
- [x] **IGC, altitude datum:** the IGC specification defines the GPS altitude
  of a B-record as the height above the WGS84 ellipsoid. The recorder writes
  the altitude above mean sea level. The two differ by the geoid undulation,
  some tens of metres in Central Europe. Tools that expect the ellipsoid show
  that offset.
  Done, by declaration: the header says `HFALGALTGPS:GEO`, in the track file
  and in every export, also of a track file from an earlier version. The
  altitudes are not converted. Test: `headerNamesTheDatumOfTheGpsAltitude` in
  `tests/tst_FlightRecorder.cpp`.
  Open: the record is the one of the CIVL specification for recorders without
  IGC approval (FAI Sporting Code, Section 7H). I know its wording from
  secondary sources only, the FAI documents could not be fetched. A tool that
  does not know the record shows the offset as before. The companion record
  for the pressure altitude, `HFALPALTPRESSURE:ISA`, is not written.
- [x] **ForeFlight:** `TotalTime` has one decimal
  (`FlightLogExportForeFlight.cpp:117-118`), so a 2-minute flight is exported
  as 0.0.
  Done: decimal hours with two decimals, so that a flight of two minutes is
  0.03. Every number of minutes has a value of its own, and a reader that
  rounds to the minute gets the minutes back. The total time is now taken
  between `TimeOff` and `TimeOn` as the file gives them, without the seconds:
  a flight from 10:00:50 to 10:02:10 has 10:00, 10:02 and 0.03, where the
  seconds alone would give 0.02. Test: `tests/tst_FlightLogExportForeFlight.cpp`
  (17 test functions), which covers the whole export, not only the total
  time.
  Correction: this item said that the column also accepts HH:MM. That came
  from the type row in our own code. ForeFlight's sample file has "Decimal or
  HH:MM" for the column, the Logbook guide for version 18.6 says "TotalTime
  requires a decimal format (e.g., 2.5)". Decimal is right under both.
  Not verified: an import into ForeFlight. Its formatting notes are behind
  the login of plan.foreflight.com. If the import rounds to tenths, the
  result is what it was before.
- [x] **ForeFlight, open points** seen while testing the export. None is
  verified against an import.
  - `TotalTime` is the time from takeoff to landing. ForeFlight's own default
    for the total time is the block time. The log has block times only when
    the user has entered them.
  - `Person1` holds the pilot name alone. The sample file gives the format of
    the column as `name;role;email;phone`, for instance `Bob Smith;PIC;`.
  - The aircraft table lists a callsign once, whatever its case, in the
    spelling of the first flight. A flight with `d-eull` then names an
    aircraft that the table has as `D-EULL`. The guide says that the IDs of
    the two tables must match; whether case counts is not known. Callsigns
    are not normalised anywhere.
  - `Date` is written as `2026-12-06`. The sample file has `10/25/20`.
  - Done, except that no point is verified by a real import into
    ForeFlight. The help articles of ForeFlight refuse automated access;
    the sample CSV of the template and the search snippets of the article
    on field formats could be read.
    - `Date`: kept. The article on field formats gives the date as
      YYYY-MM-DD, with the example 2002-01-02; the type row of the template
      says only "Text", and `10/25/20` in the sample is how a spreadsheet
      shows a date.
    - `TotalTime` is the block time if the flight has an off-block and a
      later on-block time, otherwise the time from takeoff to landing. This
      is the flight time of EASA FCL.010 for aeroplanes and TMGs, and for
      sailplanes. Block times come only from the user, so a glider pilot
      who leaves them empty gets the time in the air.
    - `Person1` is `name;PIC;`, the packed format of the template. The name
      field is the pilot in command, as in the IGC header. A semicolon in
      the name becomes a comma; an empty name leaves the column empty.
    - The aircraft ID is the callsign without surrounding spaces, in upper
      case, in both tables. The log keeps the callsign as typed.
- [x] **Pilot name:** flights from automatic detection never get one, so the
  IGC header has no pilot. A default pilot name in the settings would help.
  - Not done, by decision: the name of the pilot has legal weight, so the app
    does not fill it in automatically, at least for now. The user enters it
    in the editor.
- [x] **Milliseconds:** times are stored with `Qt::ISODate`, which drops
  milliseconds (verified by probe). A flight differs from itself after a
  restart by less than a second; nothing depends on it today.
  - Done. The setters of the four times of `Flight` drop the milliseconds
    (`Flight::toTheSecond()`), so every copy of a flight, in the session, the
    model, the database and the exports, holds its times to the second, in
    the time zone it was given. The storage format is unchanged. Tests: the
    setters in several time zones and before 1970, the text round trip of
    the database, and a detected flight with fixes at .483 s, across a
    restart.
- [x] **Locked database:** when another process holds a lock on the database,
  every write waits 5 s (the default busy timeout of Qt's SQLite driver)
  before it fails, and the app does not respond during that time. Seen in a
  test for finding 6, with a lock held from outside. Since finding 6, a
  flight that could not be stored at its landing is tried again once a
  minute, so the app would stop for 5 s every minute while the lock lasts.
  Only this app uses the database, so this is not expected in practice. A
  shorter timeout (connect option `QSQLITE_BUSY_TIMEOUT`) would limit it.
  - Done: the connection waits at most 1 s for a lock
    (`QSQLITE_BUSY_TIMEOUT=1000` in `openConnection()`). Tested in the app,
    with a lock held by Python's `sqlite3` (`BEGIN EXCLUSIVE`): under a
    lasting lock `FlightLog.save()` fails after 1002 ms instead of 5006 ms
    (old binary), and the "Flight log error" dialog appears; after the lock
    is released the same save succeeds at once; a lock of 0.3 s is waited
    out and the save succeeds (329 ms).
- [x] **Stale comments:**
  - `FlightLog.h:465` mentions `displayedTrackIndex`. (Fixed with finding 16.)
  - `FlightLogStorage.h:41` says that `FlightLog` keeps a `QList<Flight>`; the
    list is in `FlightLogModel` now.
  - `FlightLogStorage.h:127` says that `reportError()` is const; it is not.
  - `FlightLog.cpp:1123-1128` says that the process may be restarted by the
    sticky service and run without QML; `FlightLogService.java:107-111` says
    that Qt is not running in that state.
  - `AirplaneFlightDetector.h:50-52`, see finding 9.
  - Done. `displayedTrackIndex` (finding 16) and the class documentation of
    the detector, now `FlightDetector.h` (finding 9), were already fixed. The
    storage documentation names `FlightLogModel` as the keeper of the flights
    in memory, and the comment of `reportError()` no longer calls it const.
    The comment in `FlightLog::onAutoFlightDetectionChanged()` no longer
    claims that a sticky restart of the Android service runs the app without
    QML: after such a restart only the Java service runs, shows a
    notification and stops (`FlightLogService.java`). The call to
    `startUpdates()` stays: it keeps detection independent of the order in
    which QML and the setting start positioning.
- [x] **Android:** the channel names "Flight Recording" and "Flight Events" are
  hard-coded in English (`FlightLogService.java:260-275`); the other strings
  come from resources.
  - Done by merging the two channels into one, named after the app, which
    needs no translation, and without description. The channel keeps the ID
    `flightlog_channel`, so the user's settings stay; the old channel
    `flightlog_event_channel` is deleted. All notifications are now without
    sound and without heads-up banner: since Android 8 that is a setting of
    the channel, and the persistent notification must stay quiet. This
    affects the two warnings that had sound, "no position data" and
    "Android stopped the app"; during a flight the pilot should not be
    called to the phone anyway. Still English: the persistent notification
    and the restart warning (`res/values/strings.xml`, no translations).
- [x] **Android:** takeoff and landing notifications use `CATEGORY_ALARM`
  (`FlightLogService.java:401`), which can pass Do Not Disturb. `CATEGORY_EVENT`
  or `CATEGORY_STATUS` fits better.
  - Done by removing the takeoff and landing notifications, on Android and on
    iOS. During takeoff the pilot should not look at the phone, and the
    flight log shows the flight afterwards. The in-app toasts stay.
    On iOS the app no longer asks for permission to post notifications. With
    the merge of the channels (previous point), no notification uses
    `CATEGORY_ALARM` any more.
- [x] **Includes:** `FlightRecorder.cpp` uses `std::abs`, `std::round` and
  `QTimeZone`, and `FlightTrack.h` uses `std::numeric_limits`, without
  including the headers.
  - Done.

---

## Checked and found in order

- The discipline "persist first, then change the model" is applied in every
  write path, and the model emits row-granular signals as CLAUDE.md requires.
- The delegates use typed `required property` roles, and the list binds once to
  the model through `NameFilterProxyModel`.
- qmllint reports nothing for `FlightLogPage.qml` and
  `FlightLogEntryEditor.qml`.
- The ForeFlight header row, type row and data rows all have 61 columns.
  The rows with the types and the names of the columns are those of
  ForeFlight's sample file, for both tables. That file has seven more columns
  at the end of the flights table, examples of custom fields. Python's CSV
  reader reads an export with commas, quotes and line breaks in its texts as
  the app wrote it.
- Negative altitudes are zero-padded correctly in B-records (`-0139`), and are
  read back correctly.
- The IGC files of the recorder are covered by `tests/tst_FlightRecorder.cpp`
  (39 test functions). GPSBabel 1.10 reads the files that the recorder writes,
  and agrees with the recorder's own reader on dates, times, positions and
  altitudes, also for a track over midnight UTC, for the southern and western
  hemispheres, for negative altitudes and for a fix without GPS altitude.
- The `addBindValue()` loop on one prepared query in `removeMany()` works.
- Flights with an invalid start time sort consistently after all others.
- `QUuid::fromString()` accepts UUIDs without braces.
- The row menus are created on first use (`MenuToolButton`), so they do not
  slow down the list.
- `Flight::setTrackFile()` rejects path separators, and the import discards
  track file names from other devices.
