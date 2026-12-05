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

qt_add_executable(tst_AirplaneFlightDetector
    tst_AirplaneFlightDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/AirplaneFlightDetector.cpp
    ${CMAKE_SOURCE_DIR}/src/flightlog/AirplaneFlightDetector.h
    ${CMAKE_SOURCE_DIR}/src/flightlog/FlightDetector.h
)
target_include_directories(tst_AirplaneFlightDetector PRIVATE ${CMAKE_SOURCE_DIR}/src)
target_link_libraries(tst_AirplaneFlightDetector PRIVATE Qt6::Core Qt6::Positioning Qt6::Qml Qt6::Test)
add_test(NAME AirplaneFlightDetector COMMAND tst_AirplaneFlightDetector)
