#
# Set up cmake
#

cmake_minimum_required(VERSION 3.19)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(ExternalProject)
option(QTDEPLOY "Generate and run Qt deployment scripts" OFF)
option(FLIGHTLOG "Build the flight log UI and its background-location declarations (work in progress)" OFF)

# Up to Qt 6.11, Qt for iOS ships a single "ios" kit with one fat static library per
# module, with an arm64 slice for the device and an x86_64 slice for the simulator; there
# is no arm64 simulator slice, so a simulator build has to target x86_64 (which the
# simulator runs under Rosetta on Apple Silicon). Left alone, Qt's toolchain file pins
# CMAKE_OSX_ARCHITECTURES to arm64 and the link then fails with "building for
# 'iOS-simulator', but linking in object file built for 'iOS'". Since Qt 6.12 there are
# separate thin kits (ios_device, ios_simulator_arm64, ios_simulator_x86_64) whose
# toolchain files set the right architecture themselves, so leave those alone.
# This has to happen before project(), which is where the toolchain file is read.
if(CMAKE_OSX_SYSROOT MATCHES "iphonesimulator" AND CMAKE_TOOLCHAIN_FILE MATCHES "/ios/lib/cmake/"
   AND NOT CMAKE_OSX_ARCHITECTURES)
    set(CMAKE_OSX_ARCHITECTURES "x86_64" CACHE STRING "Build architectures for iOS" FORCE)
endif()


#
# Project data
#

project(enroute VERSION 3.5.19)

# Apply the macOS minimum to every target, including in-tree dependencies.
# Set this after project() identifies the target platform, but before adding targets.
if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(CMAKE_OSX_DEPLOYMENT_TARGET "14.0" CACHE STRING "Minimum macOS deployment target" FORCE)
endif()
set(APP_ID de.akaflieg_freiburg.enroute)
set(DISPLAY_NAME "Enroute")
math(EXPR PROJECT_VERSION_CODE 10000*${PROJECT_VERSION_MAJOR}+100*${PROJECT_VERSION_MINOR}+${PROJECT_VERSION_PATCH})

# GCC 15+ enables -Wsfinae-incomplete by default; it fires for every forward-declared
# QObject used in a moc-visible signature (Q_INVOKABLE/Q_PROPERTY/signals). Noise, not a
# bug. GCC-only flag, so guard it (Clang on Android would reject it).
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    add_compile_options(-Wno-sfinae-incomplete)
endif()


#
# Installation
#

include(GNUInstallDirs)


#
# Qt Setup
#

# LocationPrivate is a deliberate dependency (required by QMapLibre); silence the
# private-module warning that Qt would otherwise print on every configure.
set(QT_NO_PRIVATE_MODULE_WARNING ON)

find_package(Qt6 6.9 COMPONENTS Bluetooth Concurrent Core Gui HttpServer LinguistTools Location LocationPrivate Positioning Quick QuickControls2 Sql Svg TextToSpeech REQUIRED)
set(QT_VERSION ${Qt6Core_VERSION})

# main.cpp uses QApplication on the desktop platforms and QGuiApplication on
# the mobile ones, so Qt Widgets is only needed on the desktop.
if(NOT (CMAKE_SYSTEM_NAME STREQUAL "Android" OR CMAKE_SYSTEM_NAME STREQUAL "iOS"))
    find_package(Qt6 6.9 COMPONENTS Widgets REQUIRED)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Android")
    find_package(Qt6 6.9 COMPONENTS Sensors SerialPort WebView REQUIRED)
    include(3rdParty/android_openssl/android_openssl.cmake)
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    find_package(Qt6 6.9 COMPONENTS SerialPort WebView REQUIRED)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "iOS")
    find_package(Qt6 6.9 COMPONENTS Sensors WebView REQUIRED)
endif()

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(Qt6 6.9 COMPONENTS DBus SerialPort REQUIRED)
    find_package(Qt6 6.9 COMPONENTS WebView)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBUDEV REQUIRED libudev)
endif()

qt_standard_project_setup(I18N_TRANSLATED_LANGUAGES cs de es fr it pl)

set(CMAKE_INCLUDE_CURRENT_DIR ON)
# The per-ABI Android builds run in parallel and would all write src/.qmlls.ini,
# which makes the build fail at random.
if (NOT ANDROID)
    set(QT_QML_GENERATE_QMLLS_INI ON)
endif()
# AUTOMOC/AUTOUIC are already enabled by qt_standard_project_setup(); only AUTORCC needs setting.
set(CMAKE_AUTORCC ON)

qt_policy(SET QTP0002 NEW)
qt_policy(SET QTP0004 NEW)


#
# External Packages
#

find_package(Git REQUIRED)

if(IOS)
    # The workaround moves the app bundle to build/<config>-iphoneos, where Qt Creator does not
    # find it. Archives are device-only, so keep the default layout for simulator builds.
    if(NOT CMAKE_OSX_SYSROOT MATCHES "simulator")
        set(QT_USE_RISKY_DSYM_ARCHIVING_WORKAROUND ON)
    endif()
    set(XCODE_ATTRIBUTE_DWARF_DSYM_FILE_SHOULD_ACCOMPANY_PRODUCT "YES")
    set(PRODUCT_BUNDLE_IDENTIFIER de.akafliegfreiburg.enroute)
    set(CMAKE_XCODE_ATTRIBUTE_ASSETCATALOG_COMPILER_APPICON_NAME AppIcon)
    set(QT_ENABLE_QML_DEBUG OFF)
    include(CMakeLists_ios.txt OPTIONAL)
endif()


#
# Find GIT repository data.
#

if (EXISTS ${CMAKE_SOURCE_DIR}/.git)
    # Get the current working branch, unless it is given on the command line.
    # The Flathub build checks out a commit, leaving HEAD detached, so its
    # manifest passes -DGIT_BRANCH=main.
    if (NOT DEFINED GIT_BRANCH)
        execute_process(
            COMMAND git rev-parse --abbrev-ref HEAD
            WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
            OUTPUT_VARIABLE GIT_BRANCH
            OUTPUT_STRIP_TRAILING_WHITESPACE
            )
    endif()
    message("Currently working with git branch ${GIT_BRANCH}")

    # Get the latest abbreviated commit hash of the working branch
    execute_process(
        COMMAND git log -1 --format=%h
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_COMMIT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    message("Currently working with git Commit ${GIT_COMMIT}")

    # Get the latest commit date of the working branch
    execute_process(
        COMMAND git log -1 --format=%as
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        OUTPUT_VARIABLE GIT_DATE
        OUTPUT_STRIP_TRAILING_WHITESPACE
        )
    message("Currently working with git commit from ${GIT_DATE}")
else()
    message("Not working from a GIT directory")
    set(GIT_BRANCH "")
    set(GIT_COMMIT "")
    set(GIT_DATE "")
endif()


#
# Subdirectories
#

add_subdirectory(3rdParty)
add_subdirectory(generatedSources)
add_subdirectory(metadata)
add_subdirectory(packaging)
add_subdirectory(src)

# Unit tests, on the desktop platforms only
option(BUILD_TESTING "Build the unit tests" ON)
if(BUILD_TESTING AND NOT (CMAKE_SYSTEM_NAME STREQUAL "Android" OR CMAKE_SYSTEM_NAME STREQUAL "iOS"))
    enable_testing()
    add_subdirectory(tests)
endif()
