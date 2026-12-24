#
# Google Material Icons
#

set(material-design-icons_SOURCE_DIR
    ${CMAKE_CURRENT_SOURCE_DIR}/material-design-icons
    CACHE INTERNAL "" FORCE)


#
# KDSingleApplication
#

# For simplicity, we do not build the KDSingleApplication library, but include the source files
# into the enroute target. This saves us the overhead of
# finding and loading the library at runtime.


#
# Sunset/sunrise computation
#

# For simplicity, we do not build the sunset library, but include the source files
# into the enroute target. This avoids problems on iOS and saves us the overhead of
# finding and loading the library at runtime.


#
# spriteGenerator
#

# Build the spriteGenerator tool only when the flightMapSprites target is invoked.
# It is a host-only developer tool and must not be included in mobile builds.
if(NOT ANDROID AND NOT IOS)
    add_subdirectory(spriteGenerator EXCLUDE_FROM_ALL)
endif()


#
# enrouteOGN library
#

# Build the enrouteOGN library as a static library
add_subdirectory(enrouteOGN)



#
# Libraries that are built as part of enroute: zlib, libzip and QMapLibre
#
# All of them are linked statically, on every platform. There is nothing to
# install, and no plugin or library to copy next to the executable. The
# subdirectories are therefore added with EXCLUDE_FROM_ALL, which builds only what
# enroute needs and skips their install rules.
#
# The options of these projects are set as normal variables, not in the cache. A
# cache entry would be visible in all of enroute: BUILD_TESTING, for one, decides if
# the unit tests of enroute are built. CMP0077 makes option() respect normal
# variables, also in projects that ask for an old version of CMake.
#

set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
set(BUILD_SHARED_LIBS OFF)
set(BUILD_TESTING OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

# The top-level project sets this for the QML module of enroute. Here, it would write
# files into the source directory of QMapLibre.
set(QT_QML_GENERATE_QMLLS_INI OFF)

# Some of these projects ask for a CMake version before 3.10, about which CMake warns.
# This variable raises the version. It requires CMake 4.0, older versions ignore it.
set(CMAKE_POLICY_VERSION_MINIMUM 3.10)

# On Android, find_package(Qt6) leaves OpenGL libraries here. The checks of libzip and
# zlib for functions of the system must not use them.
set(CMAKE_REQUIRED_LIBRARIES "")

# These libraries do not expect the settings that enroute uses for its own targets.
# QMapLibre turns AUTOMOC on where it needs it.
set(CMAKE_AUTOMOC OFF)
set(CMAKE_AUTORCC OFF)
set(CMAKE_AUTOUIC OFF)

# Warnings of these libraries are not ours to fix. This applies to subdirectories
# added from here on, but not to the libraries above.
if(MSVC)
    set_property(DIRECTORY APPEND PROPERTY COMPILE_OPTIONS "/W0")
else()
    set_property(DIRECTORY APPEND PROPERTY COMPILE_OPTIONS "-w")
endif()


#
# zlib, required by libzip
#

# On iOS, the Qt libraries are static and Qt has already looked for the zlib of the
# system. Use that one, because the app must not contain two versions of zlib.
if(NOT TARGET ZLIB::ZLIB)
    set(ZLIB_BUILD_EXAMPLES OFF)
    set(SKIP_INSTALL_ALL ON)
    add_subdirectory(zlib EXCLUDE_FROM_ALL)

    # Let find_package(ZLIB) in libzip find the target above, not a library of the
    # system. These are normal variables, since Qt would see the cache as well. CMP0125
    # makes the find commands respect them.
    set(CMAKE_POLICY_DEFAULT_CMP0125 NEW)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
    set(ZLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/zlib")
    set(ZLIB_LIBRARY zlibstatic)
endif()


#
# libzip
#

# Enroute reads and writes ordinary ZIP archives only. The other compression methods
# and encryption would add dependencies.
set(LIBZIP_DO_INSTALL OFF)
set(BUILD_DOC OFF)
set(BUILD_EXAMPLES OFF)
set(BUILD_OSSFUZZ OFF)
set(BUILD_REGRESS OFF)
set(BUILD_TOOLS OFF)
set(ENABLE_BZIP2 OFF)
set(ENABLE_COMMONCRYPTO OFF)
set(ENABLE_GNUTLS OFF)
set(ENABLE_LZMA OFF)
set(ENABLE_MBEDTLS OFF)
set(ENABLE_OPENSSL OFF)
set(ENABLE_WINDOWS_CRYPTO OFF)
set(ENABLE_ZSTD OFF)
add_subdirectory(libzip EXCLUDE_FROM_ALL)


#
# QMapLibre
#

# The submodule is a fork that carries patches for enroute, see doc/maplibre.md. The
# unit test MapLibreLabels fails if the patch for the airspace labels is missing.
set(MLN_QT_STATIC ON)
set(MLN_QT_INSTALL OFF)
set(MLN_QT_WITH_INTERNAL_ICU ON)
set(MLN_QT_WITH_LOCATION ON)
set(MLN_QT_WITH_TESTS OFF)
set(MLN_QT_WITH_WIDGETS OFF)
set(MLN_WITH_WERROR OFF)
add_subdirectory(maplibre-native-qt EXCLUDE_FROM_ALL)

# Directory that contains the QML module "MapLibre". The QML tools need it to resolve
# "import MapLibre".
set(ENROUTE_MAPLIBRE_QML_DIR
    ${CMAKE_CURRENT_BINARY_DIR}/maplibre-native-qt/src/location/plugins
    CACHE INTERNAL "")

# Link the QtLocation plugin and the QML module of QMapLibre into an executable. This
# replaces qmaplibre_location_setup_plugins(), which works for an installed QMapLibre
# only. Together with the directory above, this is the only place in enroute that
# depends on the names of the plugins.
function(enroute_setup_maplibre_plugins target)
    target_link_libraries(${target}
        PRIVATE
        QMapLibre::PluginGeoServices
        QMapLibre::PluginQml
    )
    set_target_properties(${target} PROPERTIES QT_QML_IMPORT_PATH "${ENROUTE_MAPLIBRE_QML_DIR}")

    # Import path for the code model of Qt Creator
    set(import_path ${QML_IMPORT_PATH})
    list(APPEND import_path "${ENROUTE_MAPLIBRE_QML_DIR}")
    list(REMOVE_DUPLICATES import_path)
    set(QML_IMPORT_PATH ${import_path} CACHE STRING "QML import path for Qt Creator" FORCE)
endfunction()
