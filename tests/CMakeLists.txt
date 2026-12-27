#
# Unit tests
#
# Each test compiles the sources that it tests directly, instead of linking the
# app or a library. This keeps the tested classes honest: a class that reaches
# for GlobalObject, or for another part of the app, stops linking here.
#
# Run the tests with "ctest --test-dir <build directory> --output-on-failure".
#

find_package(Qt6 COMPONENTS Test QUIET)
if(NOT Qt6Test_FOUND)
    message(STATUS "Qt Test not found. The unit tests are not built.")
    return()
endif()

qt_add_executable(tst_FlightDetector
    tst_FlightDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightDetector.h
)
target_include_directories(tst_FlightDetector PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightDetector PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightDetector COMMAND tst_FlightDetector)

# Flight.cpp is left out: it needs Navigation::Aircraft, and with it the app.
# The test covers what the header defines. Flight.h is not listed either: moc
# would then generate code that refers to the meta-object of the aircraft.
qt_add_executable(tst_Flight
    tst_Flight.cpp
)
target_include_directories(tst_Flight PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_Flight PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME Flight COMMAND tst_Flight)

# FlightLogExportJSON uses the class Flight, but only what the header defines.
# Flight.cpp is left out, as above.
qt_add_executable(tst_FlightLogExportJSON
    tst_FlightLogExportJSON.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportJSON.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportJSON.h
)
target_include_directories(tst_FlightLogExportJSON PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightLogExportJSON PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightLogExportJSON COMMAND tst_FlightLogExportJSON)

# The same holds for FlightLogExportForeFlight.
qt_add_executable(tst_FlightLogExportForeFlight
    tst_FlightLogExportForeFlight.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportForeFlight.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportForeFlight.h
)
target_include_directories(tst_FlightLogExportForeFlight PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightLogExportForeFlight PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightLogExportForeFlight COMMAND tst_FlightLogExportForeFlight)

qt_add_executable(tst_FlightSession
    tst_FlightSession.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightDetector.h
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportJSON.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightLogExportJSON.h
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightRecorder.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightRecorder.h
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightSession.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightSession.h
)
target_include_directories(tst_FlightSession PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightSession PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightSession COMMAND tst_FlightSession)

# As for FlightLogExportJSON: the class Flight, without Flight.cpp
qt_add_executable(tst_FlightEdit
    tst_FlightEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightEdit.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightEdit.h
)
target_include_directories(tst_FlightEdit PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightEdit PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightEdit COMMAND tst_FlightEdit)

# As for FlightLogExportJSON: the class Flight, without Flight.cpp
qt_add_executable(tst_FlightRecorder
    tst_FlightRecorder.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightRecorder.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightRecorder.h
)
target_include_directories(tst_FlightRecorder PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_FlightRecorder PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME FlightRecorder COMMAND tst_FlightRecorder)

# Checks a patch that enroute carries for MapLibre Native, see doc/maplibre.md. Unlike
# the tests above, this one links a library: QMapLibre, which contains MapLibre Native.
# It uses internal headers of MapLibre Native, hence the include directories.
qt_add_executable(tst_MapLibreLabels
    tst_MapLibreLabels.cpp
)
target_include_directories(tst_MapLibreLabels SYSTEM PRIVATE $<TARGET_PROPERTY:mbgl-core,INCLUDE_DIRECTORIES>)
target_link_libraries(tst_MapLibreLabels PRIVATE QMapLibre::Core Qt6::Core Qt6::Test)
add_test(NAME MapLibreLabels COMMAND tst_MapLibreLabels)

qt_add_executable(tst_GlideRange
    tst_GlideRange.cpp
    ${CMAKE_SOURCE_DIR}/src/navigation/GlideRange.cpp
    ${CMAKE_SOURCE_DIR}/src/navigation/GlideRange.h
    ${CMAKE_SOURCE_DIR}/src/navigation/GlideRangeGeoJSON.cpp
    ${CMAKE_SOURCE_DIR}/src/navigation/GlideRangeGeoJSON.h
    ${CMAKE_SOURCE_DIR}/src/navigation/TerrainGrid.cpp
    ${CMAKE_SOURCE_DIR}/src/navigation/TerrainGrid.h
)
target_include_directories(tst_GlideRange PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_GlideRange PRIVATE Qt6::Core Qt6::Positioning Qt6::Test)
add_test(NAME GlideRange COMMAND tst_GlideRange)
