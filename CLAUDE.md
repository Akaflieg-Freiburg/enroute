# Project: enroute

## Build & lint
# The system Qt under /usr/lib64 is incomplete; build against the Qt online-installer
# build under ~/Software/buildsystems/Qt. Auto-detect the newest version (it changes
# over time) and pass it as the prefix — do NOT hardcode a version number.
# Development happens on both Linux (kit dir "gcc_64") and macOS (kit dir "macos"),
# so detect whichever desktop kit is present — do NOT hardcode the platform either.
QTDIR=$(find ~/Software/buildsystems/Qt -maxdepth 2 -type d \( -name gcc_64 -o -name macos \) | sort -V | tail -1)
cmake -B build/claude -G Ninja -DCMAKE_BUILD_TYPE=Debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_PREFIX_PATH="$QTDIR"
cmake --build build/claude
cmake --build build/claude --target all_qmllint   # lint all QML (resolves project modules)
ctest --test-dir build/claude --output-on-failure  # unit tests (tests/), built with the app
# NOTE: the unit tests cover only a few classes without dependencies on the rest of the
# app (so far: the flight detector, the automatic recording of flights with its track
# recorder and its IGC files, the rules of the flight editor, the export formats of
# the flight log, JSON and ForeFlight CSV, what Flight.h defines of a flight, the
# glide range over terrain, and the patch of MapLibre for the airspace labels). For
# everything else, verify via build + qmllint (and, if needed, by launching the app).
# zlib, libzip and QMapLibre are submodules in 3rdParty and are built with the app; nothing
# needs to be installed into the Qt kit. After cloning or switching branches, run
#   git submodule update --init --recursive
# QMapLibre and MapLibre Native are forks with patches for enroute, see doc/maplibre.md.
# The flight log (src/flightlog, FlightLogPage.qml) is work in progress and hidden in
# default builds. Add -DFLIGHTLOG=ON to the configure line to work on it. The option is
# cached in build/claude, so pass -DFLIGHTLOG=OFF/ON explicitly when the state matters.

## Conventions & rules
- Always build into build/claude (pass -B build/claude). Never configure into the repo
  root or into build/ directly, and do not create any other build directory.
- Don't hand-edit moc_*, qrc_*, or anything under build/ — they're generated.
- New C++ type exposed to QML: add QML_ELEMENT, ensure the file is in the module's
  SOURCES, then rebuild before assuming QML can see it.
- New .qml file: add it to QML_FILES in CMakeLists.txt, or it won't be in the module.
- After editing C++ headers, rebuild — moc-generated code won't update otherwise.
- A display is available (DISPLAY=:0 / Wayland). Launching the app puts a real window on
  the user's live desktop and may use real sensors/Bluetooth/position — don't launch it
  unprompted; ask first.
- Match existing qmlformat / clang-format style; don't reformat unrelated lines.
- Bindings must consume every dependency they rely on. Never "mention" a property
  (`Foo.bar; return f()`) to force re-evaluation: the QML-to-C++ compiler drops
  unused reads together with their change captures. Use the value in the
  expression, pass it to the C++ function as an argument (e.g.
  `metar.summary(Navigator.aircraft, Clock.time)`), or use a Connections handler
  with an imperative assignment.
- Lists over library data bind once to an item model: the library is a
  QAbstractListModel (WaypointLibrary, VACLibrary, Librarian.aircraftModel /
  routesModel); pages filter and sort through NameFilterProxyModel or
  DistanceSortProxyModel (src/ui/). No Q_INVOKABLE functions returning arrays as
  list models, no reload triggers. Delegates declare typed `required property`
  roles (`required property waypoint waypoint`), not `modelData`.
- Library-style data emits row-granular signals (begin/endInsertRows,
  begin/endRemoveRows, dataChanged); beginResetModel only for bulk replacement.
- A test in tests/ compiles the sources it tests directly, without the app. Classes
  under test (so far: FlightDetector, FlightSession, FlightRecorder, FlightEdit,
  FlightLogExportJSON, FlightLogExportForeFlight, GlideRange, GlideRangeGeoJSON,
  TerrainGrid, and of Flight what its header defines) must not use GlobalObject, the clock or other
  parts of the app; they take what they need as arguments. The exception is tst_MapLibreLabels, which
  links QMapLibre. A test for a known defect states the wanted
  behaviour and is marked QEXPECT_FAIL until the fix.
