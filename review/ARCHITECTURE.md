# Enroute Architecture Review

2026-11-16 · Simon Schneider · updated 2026-12-21

The codebase is in good shape for its size (135 C++ files, ~66k lines; 87 QML
files, ~22k lines), but a few decisions limit maintainability, security and
testability. This review proposes starting with small, low-risk fixes and a
test target, and splitting the larger refactorings into small pull requests
once we agree on direction.

Basis: reading the code on `main` (commit `c6ff5f280`), rechecked against
`2d02555e3`. Nothing was measured or reproduced in the running app unless
stated.

## Quick fixes

Three issues are small enough to fix right away. The first is a user-visible
bug found by reading the code, not yet reproduced in the app. A fourth, the
Android version check in `Global.qml`, has been fixed since (`b0f014491`).

| Issue | Where | Effect | Proposed fix |
| --- | --- | --- | --- |
| Read NOTAMs are reset after every app update | `NOTAMProvider.cpp:56` | The NOTAM cache is only accepted for the same `GIT_COMMIT`, and the read markings live in that cache. After an update, all NOTAMs show as unread again. | Use a format version instead of the commit, or store the read markings separately. |
| "Ignore SSL problems" is global and permanent | `SSLErrorHandler.cpp:47` | Once enabled, TLS errors are ignored for all servers, including aviation data, NOTAMs and weather. | Accept a certificate problem per server and per session. |
| Signing certificate hash hardcoded | `src/CMakeLists.txt:823` | The hash belongs to a certificate that expired on Nov 10, 2026, and is still in place; breaks on every renewal. | Read it from an environment variable or fastlane setting. |

## Architecture findings

Sixteen decisions are worth revisiting. The most important are the plain-text
password storage, the global service locator and the size of `GeoMapProvider`.

| # | Area | Current decision | Problem | Proposed change |
| --- | --- | --- | --- | --- |
| 1 | Security | `PasswordDB` stores traffic receiver Wi-Fi passwords in `trafficDataReceiverPasswordDB.dat` via `QDataStream` | Passwords in plain text, included in device backups | Keychain (Apple), Keystore (Android); QtKeychain for desktop would be a new dependency |
| 2 | Security | No checksum or signature for downloaded maps and aviation data | Tampering is undetected, especially with SSL checks off | SHA-256 per file in `maps.json`; a signature would need server changes |
| 3 | Services | `GlobalObject`: 21 lazily created static singletons, ~380 calls in 78 files | Hidden dependencies; start-up order depends on first access; shutdown order implicit | Keep `GlobalObject` as the one place that wires services; pass dependencies via constructors, module by module |
| 4 | Services | `GeoMapProvider` (~1,490 lines) loads data, caches, generates GeoJSON, runs the tile server, raster maps, terrain and searches | Every change touches one central class | Split into aviation data store, map style + tile server, terrain |
| 5 | Traffic | FLARM, GDL90 and XGPS parsers are methods of `TrafficDataSource_Abstract` | Every transport carries every parser and its state; a new protocol changes the base class | Separate parser classes used by the transports |
| 6 | Map data | All aviation data reaches the map as one GeoJSON (`aviationData.json`, 8.5 MB) via the local tile server, regenerated on every change | Memory and start-up time grow with regions | Vector tiles for aviation data (needs the data server) |
| 7 | Settings | `GlobalSettings` exists, but `QSettings` is also used directly in 9 other files | No overview of settings; renames and migrations are error-prone | All settings through `GlobalSettings` |
| 8 | Errors | Functions return translated strings as errors, e.g. `WaypointLibrary.cpp:170` | Logic and UI text mixed; errors can't be distinguished | A result type (`std::expected`) and translation in the UI |
| 9 | Network | Requests built in `Downloadable_*`, `NOTAMProvider`, `WeatherDataProvider`, `FileExchange` with a global `QNetworkAccessManager` | Timeouts, retries, headers inconsistent; not replaceable in tests | A small HTTP layer passed to the services |
| 10 | Persistence | ~18 ad-hoc `QDataStream` formats without explicit format versions | Format changes can't be detected safely | Explicit versions; see [Persistence](#persistence) |
| 11 | Threading | Only the aviation data cache is built in the background; NOTAM, weather and file imports parse on the main thread | Possible stutter on older phones (not measured) | Measure first, then move heavy parsing to background tasks |
| 12 | UI | Navigation through `Global.qml`, which holds `appWindow`, `stackView`, `drawer`, `dialogLoader`; pages pushed by string path (27 times in `main.qml`) | Any component navigates anywhere; typos fail only at runtime | A central navigation helper with typed page references |
| 13 | UI | Large QML files with logic: `main.qml` 1,301 lines (34 functions), `FlightRouteEditor.qml` 1,248, `FlightMap.qml` 1,034, `MFM.qml` 994 | Hard to read and change | Split into components; move logic to C++ |
| 14 | Build | All sources compiled straight into the executable; `qt_add_executable` written 5 times in an 828-line `src/CMakeLists.txt` | Tests have to compile the sources they need themselves (as `tests/` does today); every new file added in several places | An internal library plus a thin app target; platform files via `target_sources` |
| 15 | Build | Dependencies built manually in a separate repo, copied into `~/Qt` by a local script | Hard to reproduce, fragile on version changes | Build them in-tree as submodules (PR #699, not merged yet) or as versioned packages in CI |
| 16 | Code | `DemoRunner` (1,039 lines) is part of the release app; `weather/Decoder.cpp` (3,379 lines) is a heavily modified copy of metaf | Test code ships; upstream decoder fixes can't be taken over | Build option for `DemoRunner`; keep the decoder but cover it with tests |

**Worth keeping:** declarative QML registration (`QML_ELEMENT`,
`QML_SINGLETON`), bindable properties, list models as `QAbstractListModel`,
compile-time platform adaptors, atomic file writes (`saveFileAtomically`), and
the CI smoke test.

## Naming

Several class names describe a domain concept while the class does something
else, such as calculating, holding a list or serving data. A few naming
conventions are also used inconsistently.

### Names that don't match what the class does

| Class | What it does | Problem | Possible name |
| --- | --- | --- | --- |
| `Navigation::Atmosphere` | Static ICAO standard atmosphere calculations, plus `relativeHumidity()`, which is not part of the standard atmosphere | Reads like a data object | `StandardAtmosphere` (the established term for the model), with humidity moved out; or a namespace with free functions |
| `Weather::DensityAltitude` | Static calculations; a public `calculateDensityAltitudeInternal()` | Reads like a value type; the `Internal` function is public | Merge into the atmosphere calculations; make the internal function private |
| `Weather::Observer` | Holds METAR and TAF for one waypoint, i.e. a weather station | Clashes with the observer pattern and with `Traffic::TrafficObserver` | `Weather::Station` |
| `Weather::ObserverList` | Sorted list of all weather stations | Same | `Weather::StationList` |
| `Traffic::TrafficObserver` | Traffic list sorted by relevance | Doesn't observe in the pattern sense | `TrafficList` |
| `Weather::Decoder` | Turns parsed METAR/TAF elements into readable, translated text | Parsing is done by metaf, not by this class | `Weather::Explainer` or `MetarTafText` |
| `GeoMaps::GeoMapProvider` | Aviation data store, GeoJSON generation, tile server, raster maps, terrain, searches | Name covers only part of it; header still mentions MapBoxGL | Resolved by splitting it (finding 4) |
| `DataManagement::DataManager` | Downloads and updates maps and data files | "Data" and "Manager" say little | `DownloadManager` or `MapDownloads` |
| `Navigation::Navigator` | Flight route, aircraft, flight status, remaining route info | "Main hub" with no clear responsibility | Split before renaming |
| `Librarian` | Aircraft and route libraries, plus text assets (license, info pages) | Two unrelated jobs | Separate library and text asset classes |
| `Sensors` | Ambient pressure and temperature sensors | Generic | `AmbientSensors` |
| `Navigation::Clock` | Current time, timers, time formatting | Not navigation-specific | Move to a general namespace |
| `ImFixer` (in `PlatformAdaptor_iOS.h`) | iOS input-method workaround | Unclear abbreviation | `InputMethodWorkaround` |

### Inconsistent conventions

- **Abstract base classes:** `TrafficDataSource_Abstract` and `Downloadable_Abstract`
  (suffix with underscore), `DataFileAbstract` (suffix without underscore).
- **Underscores in class names:** `Notification_DataUpdateAvailable`,
  `Downloadable_SingleFile`, `TrafficFactor_WithPosition`, against Qt's
  CamelCase.
- **Acronyms:** fully upper case in `METAR`, `TAF`, `NOTAM`, `MBTILES`, `CUP`,
  `GPX`, but mixed in `GeoJSON`, `MapURL`, `TripKit`.
- **Namespaces:** `NOTAM::NOTAM` (namespace and class share a name),
  `Flightlog` namespace vs. `FlightLog` class, `Notifications` namespace vs.
  `notification/` directory.
- **Struct names:** lower case in `altitudeElement`, `aviationDataCacheResult`,
  `chartEntry`, `updateLogEntry`; upper case elsewhere.
- **Copied documentation:** `PlatformAdaptor_iOS.h` is documented as "Template
  implementation of PlatformAdaptor".

### Cost of renaming

Class names are also translation contexts: `tr()` uses the class name, and the
`.ts` files contain about 118 contexts. Renaming a class makes its strings
untranslated until the contexts in all `.ts` files are renamed too. This can be
scripted, but it has to be part of every rename. Renames also touch QML, where
many classes are registered under their C++ name, and cause merge conflicts
with ongoing work. Renaming is cheapest together with the refactoring of the
same class, not as a separate pass.

## Directory structure

The directories under `src/` mix three ordering principles: by feature
(`traffic/`, `notam/`, `weather/`), by technical layer (`ui/`, `fileFormats/`,
`dataManagement/`) and by language (`qml/`). Finding a feature's code therefore
means looking in several places.

| Issue | Today | Problem |
| --- | --- | --- |
| QML sorted by kind, not by feature | All 87 QML files in `src/qml/`, split into `items/` (46), `pages/` (22), `dialogs/` (18) | The traffic UI (`Traffic.qml`, `TrafficLabel.qml`, `TrafficReceiver.qml`, `ConnectionManager.qml`, `AddBTDeviceDialog.qml`) is spread over three directories and far from `traffic/`. `items/` mixes reusable controls (`FilterField`, `DecoratedListView`) with whole map screens (`MFM`, `FlightMap`, 1,000 lines each). Whether a file is a page or a dialog says little about what it belongs to. |
| Loose files in `src/` | `main.cpp`, `GlobalObject`, `GlobalSettings`, `Librarian`, `DemoRunner`, `Sensors`, `FileLibraryModel` | No home for app wiring, settings and test helpers; `Sensors` belongs to positioning |
| Large flat directories | `traffic/` 52 files, `platform/` 30, `fileFormats/` 28 | In `traffic/`, data sources (9 transports), parsers (finding 5), receiver connection and scanning, databases (`FlarmnetDB`, `TransponderDB`, `PasswordDB`) and traffic objects sit side by side |
| Unclear boundaries | `geomaps/` (data, tile server, waypoints, VAC), `flightMap/` (only map styles and sprites), `ui/` (proxy models and two Quick items) | `flightMap/` sounds like the map code but holds resources; `ui/` holds models that belong to their features |
| Platform code split | Resources in `android/`, `ios/`, `macos/`; the matching C++ in `platform/` as `*_Android`, `*_iOS`, … | A platform change touches two places |

**My opinion:** group by feature, and keep a feature's C++ and QML together.
The layer split was reasonable while the app was small; at 135 C++ and 87 QML
files it costs more than it saves. Concretely:

- One directory per feature with its C++, its QML and, where large enough,
  subdirectories, e.g. `traffic/sources/`, `traffic/parsers/`,
  `traffic/qml/`.
- A `common/` (or `controls/`) directory for reusable QML controls and C++
  helpers such as the proxy models, instead of `items/` and `ui/`.
- An `app/` directory for `main.cpp`, `GlobalObject`, `GlobalSettings`,
  `DemoRunner` and `main.qml`.
- Platform code per platform: `platform/android/`, `platform/ios/`, … with
  C++ and resources together.
- Map styles and sprites under the map feature, e.g. `map/styles/`.

The QML module doesn't stand in the way: all files belong to one module
(`akaflieg_freiburg.enroute`), so QML types are found by name, regardless of
the directory. What breaks are paths: about 74 string paths in QML (pages and
dialogs pushed by file name, `Qt.resolvedUrl("../pages/…")`) and the
`QML_FILES` list in `src/CMakeLists.txt`.

**Best done together with** the internal library (finding 14) and the
navigation helper (finding 12): once each feature is its own CMake target and
QML module, the directory is the module boundary, and the navigation helper
removes most string paths. Moving files alone is cheap, but every open branch
gets conflicts, so it should be one pull request at a quiet time, with
`git log --follow` keeping the history readable.

## Battery and performance

In flight, the map is most likely redrawn at the display's full frame rate for
the entire flight, even when it moves by only a pixel or two per second. Nothing
here was measured; the findings come from reading the code.

| # | Finding | Where | Effect | Proposed change |
| --- | --- | --- | --- | --- |
| P1 | Map center and bearing follow `animatedCoordinate` and `animatedTT`, which animate for 1 s after every GPS fix. GPS delivers a fix every second, so in flight an animation is always running. | `FlightMap.qml:123–133`, `MFM.qml:419, 441–453` | Qt renders at the display refresh rate (60 Hz, up to 120 Hz on newer phones) while any animation runs, and MapLibre redraws the whole map every frame. Example: at 100 kt (51 m/s) and a zoom where 10 km is 300 px, the aircraft moves about 1.5 px per second, so about 60–120 frames per second are rendered for 1.5 px of movement. | Measure first. Then render at a lower rate, e.g. step the position with a timer at 5–15 Hz instead of a continuous animation, or skip the animation when the movement per fix is only a few pixels. `PixelFilteredCoordinate` already covers the parked case (under 1 px) and could be extended. |
| P2 | Same pattern in the side view and for traffic: 1 s animations that are restarted every second | `Sideview.qml:169–172`, `TrafficLabel.qml:48, 99`, `FlightMap.qml:794–821` | Keeps the render loop busy even with the map paused or the aircraft parked, as long as the side view is open or traffic is shown | Same approach as P1 |
| P3 | Pressure and temperature sensors are always active on mobile devices and polled every second | `Sensors.cpp:39–47` | Small but constant cost, also when no page shows the values | Activate only while a consumer needs them |
| P4 | Traffic objects are updated every second, even without a traffic receiver; a TODO notes the missing pause in the background | `TrafficDataProvider.cpp:52–60` | Constant wake-ups | Run only while a receiver is connected |
| P5 | On iOS, all traffic data sources try to reconnect every minute, in addition to the general 5-minute reconnection | `PlatformAdaptor_iOS.cpp:78–82`, `TrafficDataProvider.cpp:109` | Network wake-ups throughout the session, also without a receiver | One reconnection policy for all platforms, with back-off |
| P6 | With the flight log enabled, Android keeps the event loop running in the background (`background_running`), so all foreground timers keep running too | `AndroidManifest.xml.in:241`, `main.cpp:270–284` | Not relevant in default builds; matters once the flight log ships | Pause UI-related timers and sensors when the app is in the background |

**Already handled well:** the parked aircraft no longer starts animations
(`PixelFilteredCoordinate`), animations are disabled while the map is hidden,
the tile server and window are suspended in the background, and iOS background
location is enabled only on request. Weather (every 30 min) and NOTAM updates
(on route or position change) are not a concern.

**How to measure:** a simulated or replayed flight (`TrafficDataSource_Simulate`
or a recorded file via `TrafficDataSource_File`), measured with Xcode
Instruments (Energy Log, frame rate) on iOS and `adb shell dumpsys gfxinfo` and
`batterystats` on Android. Comparing battery drain per hour before and after a
change gives a figure that can be shared with users.

## Persistence

The app stores its data in many separate files with different formats; only
the flight log uses SQLite (`userdata.db`). The categories differ in how well
they would fit a database: structured user data benefits most, while exchange
formats, maps and caches are better kept as files.

| Category | Files today | Size (sample install) | Recommendation |
| --- | --- | --- | --- |
| Downloaded maps | `aviation_maps/` (`.geojson`, `.mbtiles`), `maps.json` | 514 MB | Keep as files; formats come from the map server, `.mbtiles` is already SQLite |
| Derived caches | `aviationData.json`, `notam.dat`, `weather.dat` | 9 MB | Keep as files with an explicit format version instead of `GIT_COMMIT` |
| Structured user data | `waypoint library.geojson`, `VAC.data`, `connectionInfos.data`, read NOTAM markings | small | Move into `userdata.db` |
| Exchange formats | `flight routes/*.geojson`, `aircraft/*.json`, `tracks/*.igc`, `VAC/*.webp` | small | Keep as files, optionally indexed in `userdata.db` |
| Secrets | `trafficDataReceiverPasswordDB.dat` | small | OS password store, not SQLite |
| Flight log (work in progress) | `userdata.db` | small | Already SQLite |

**Why SQLite for structured user data:** transactions, changes to single rows
instead of rewriting whole files, schema migrations via `PRAGMA user_version`,
indexes (e.g. waypoints near a position), and consistent updates across related
data such as a flight log entry and its track.

**Why files for the rest:** map files and exchange formats are defined elsewhere
and imported or exported by users; a damaged file loses one route instead of
all user data; large binaries (images, tracks) don't belong in SQLite as blobs;
caches can be regenerated anyway.

**Costs and risks:** a one-time import of the old files, kept in the code for a
long time because users update at very different times; QtSql needs one
connection per thread; every existing installation gets migrated.

## Testing

The project has a first test target: `tests/` holds seven Qt Test programs
for the flight log (flight detection, recording, sessions, editing, export),
built on desktop with `BUILD_TESTING` and run by `ctest` in `linux.yml`. Each
test compiles the sources it needs directly. Extending this to the rest of the
code needs an internal library (finding 14) and decoupling logic from
`GlobalObject` (finding 3). Besides `ctest`, CI runs `--smoke-test` and
qmllint.

| Layer | Tool | First targets | Prerequisite |
| --- | --- | --- | --- |
| Unit tests | Qt Test + CTest | `units/`, `fileFormats/` parsers (CUP, CUB, OpenAir, FPL, PLN, GPX), METAR/TAF decoding, NOTAM abbreviation expansion, FLARM/GDL90 parsing | Internal library; logic free of `GlobalObject` (e.g. `NOTAM::richText` reads the read state at `NOTAM.cpp:315`) |
| Snapshot tests | Qt Test + checked-in data | Real NOTAMs, METARs, receiver logs in `tests/data` with expected output; any change shows as a diff | Agree which real data may be public |
| Integration tests | Qt Test | NOTAMProvider, WeatherDataProvider, Navigator, traffic sources | Replaceable network layer (finding 9) and injected services (finding 3) |
| UI flows | Extended `DemoRunner` smoke test, Qt Quick Test for components | Create a route, import a waypoint, open a NOTAM | None beyond today's smoke test |
| CI | `ctest` in `linux.yml` (in place), optionally with AddressSanitizer/UBSan; `ctest` on macOS too | All of the above | Test target (in place for the flight log) |

Screenshot comparison and platform UI automation (XCUITest, Espresso, Appium)
are possible but fragile for a Qt-rendered UI; not recommended for now.

## Effort

Rough estimates. "With Claude Code" means Claude Code (Opus 5.5) implements,
builds and runs the checks, and a developer reviews each step. Agreeing on
direction is not included. Device testing, store reviews and upstream review
don't get faster; they are listed in the last column.

| Item | Manual | With Claude Code | Stays manual |
| --- | --- | --- | --- |
| Read NOTAMs reset after updates | 1 h | 15 min | Testing an update |
| Signing certificate configuration | 2 h | 30 min | One test release |
| Settings through `GlobalSettings` (7) | 1–2 d | 2–4 h | Review |
| Internal library, CMake cleanup, test setup (14) | 2–3 d | 0.5–1 d | CI on all 5 platforms |
| Format versions for binary files (10) | 1–2 d | 2–4 h | Update test with old data |
| SSL per server/session + checksums (2) | 2–5 d | 1–2 d | Server side for `maps.json` |
| Passwords in the OS password store (1) | 1 week | 1–2 d | Testing on iOS, Android, macOS |
| SQLite for structured user data, incl. import | 1–2 weeks | 2–4 d | Migration tests with real old installations |
| Separate traffic parsers (5) | 1 week | 1–2 d | Tests with real receivers or recorded logs |
| Result type instead of translated error strings (8) | 1–2 weeks | 2–4 d | Review |
| Navigation helper + splitting large QML files (12, 13) | 1–2 weeks | 3–5 d | Clicking through on phone and desktop |
| Split `GeoMapProvider` (4) | 1–2 weeks | 3–5 d | Review, map checks |
| Battery: measure, then lower the render rate in flight (P1, P2) | 1–2 weeks | 2–4 d | Measuring on devices; judging smoothness |
| Battery: sensors, traffic timers, reconnection (P3–P5) | 1–2 d | 2–4 h | Testing with a real receiver |
| Renames incl. translation contexts and QML | 3–5 d | 1–2 d | Review; agreeing on names |
| Directory structure by feature, incl. QML paths and CMake | 2–3 d | 0.5–1 d | Agreeing on the layout; rebasing open branches |
| Main-thread load: measure, then move (11) | 1–2 weeks | 2–4 d | Measuring on an older phone |
| Reproducible dependency build (15) | 1 week | 2–3 d | CI secrets and access |
| `GlobalObject` → constructor dependencies (3) | 4–6 weeks | 1.5–2.5 weeks | Review in many small PRs |
| Vector tiles for aviation data (6) | several weeks + server | 1–2 weeks | Server pipeline (not in this repo) |
| **Total** | **roughly 4–6 months** | **roughly 6–10 weeks** | |

The biggest risk for the large items (3, 4, 12, 13) is merge conflicts with
ongoing development, not programming speed. Many small, separate pull requests
help more than tooling.

## Proposed order

1. Quick fixes: NOTAM read state, SSL scope, signing configuration.
2. Measure battery drain in a simulated flight; if confirmed, lower the render
   rate in flight (P1, P2).
3. Internal library (14), then unit tests for pure logic beyond the flight log.
4. Passwords in the OS password store (1) and download checksums (2).
5. Format versions (10), then structured user data into `userdata.db`.
6. Settings (7), network layer (9) and error type (8) alongside the tests.
7. Incrementally: `GlobalObject` (3), `GeoMapProvider` (4), traffic parsers (5),
   QML structure (12, 13), directory structure by feature together with the
   internal library (14).
8. Only after measuring: main-thread load (11) and vector tiles (6).

## Questions to agree on

- Is the direction (library + Qt Test, constructor injection, SQLite for
  structured user data) acceptable?
- May real NOTAM, METAR and receiver data be checked in as public test data?
- Is a new dependency (QtKeychain) acceptable for desktop password storage?
- Can the data server publish checksums, and later vector tiles?
- Should the directories be organised by feature, with C++ and QML together?
- Which naming conventions should apply (abstract classes, underscores,
  acronyms), and should renames happen only together with refactorings?
