#
# Third-party dependencies, built in-tree.
#
# Historically zlib, libzip and maplibre-native-qt lived in a separate
# repository ("enrouteDependencies") and had to be built and installed against the
# Qt kit *before* enroute could be configured. They are now git submodules under
# 3rdParty/ and are compiled as part of the enroute build, so a fresh clone with
# `git submodule update --init --recursive` is self-contained.
#

#
# Save RPATH settings to restore them later: some of the dependencies below
# overwrite the RPATH / pkg-config settings of the main project.
#
set(_SAVED_CMAKE_INSTALL_RPATH "${CMAKE_INSTALL_RPATH}")
set(_SAVED_CMAKE_INSTALL_RPATH_USE_LINK_PATH "${CMAKE_INSTALL_RPATH_USE_LINK_PATH}")
set(_SAVED_CMAKE_MACOSX_RPATH "${CMAKE_MACOSX_RPATH}")
set(_SAVED_PKG_CONFIG_RPATH "${PKG_CONFIG_RPATH}")

#
# Silence warnings coming from the vendored libraries while keeping enroute's own
# source tree warning-free. Applies to 3rdParty/ and everything below it.
#
if(MSVC)
    set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "/W0")
else()
    set_property(DIRECTORY PROPERTY COMPILE_OPTIONS "-w")
endif()

# Static libraries below may be linked into shared libraries, so compile them
# position-independent.
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

#
# The top-level project sets QT_QML_GENERATE_QMLLS_INI ON so that qmlls (the QML
# language server) finds the build directory and import paths of enroute's own QML
# module (src/.qmlls.ini). Left ON, it also makes every qt_add_qml_module() write a
# .qmlls.ini into its *source* directory - including inside the maplibre-native-qt
# submodule, which we neither edit nor want to pollute (and the superproject's
# gitignore cannot cover files inside a submodule). Switch it off for the whole
# 3rdParty tree; src/ is a sibling scope and keeps the setting from the top level.
#
set(QT_QML_GENERATE_QMLLS_INI OFF)

#
# Helper: add a subdirectory but restore the RPATH / pkg-config settings afterwards.
#
function(add_subdirectory_with_rpath_isolation dir)
    set(SAVED_INSTALL_RPATH "${CMAKE_INSTALL_RPATH}")
    set(SAVED_INSTALL_RPATH_USE_LINK_PATH "${CMAKE_INSTALL_RPATH_USE_LINK_PATH}")
    set(SAVED_MACOSX_RPATH "${CMAKE_MACOSX_RPATH}")
    set(SAVED_PKG_CONFIG_RPATH "${PKG_CONFIG_RPATH}")

    add_subdirectory(${dir} ${ARGN})

    set(CMAKE_INSTALL_RPATH "${SAVED_INSTALL_RPATH}" PARENT_SCOPE)
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH "${SAVED_INSTALL_RPATH_USE_LINK_PATH}" PARENT_SCOPE)
    set(CMAKE_MACOSX_RPATH "${SAVED_MACOSX_RPATH}" PARENT_SCOPE)
    set(PKG_CONFIG_RPATH "${SAVED_PKG_CONFIG_RPATH}" PARENT_SCOPE)
endfunction()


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
# zlib (compression library, required by libzip)
#
# Build zlib and libzip statically on every platform. This keeps both dependencies
# private to enroute and avoids deployment/RPATH differences between platforms.
set(ZLIB_BUILD_SHARED OFF CACHE BOOL "Do not build the shared zlib")
set(ZLIB_BUILD_STATIC ON CACHE BOOL "Build the static zlib")
set(ZLIB_BUILD_TESTING OFF CACHE BOOL "Do not build the zlib examples")
set(ZLIB_INSTALL OFF CACHE BOOL "Do not install zlib into the enroute prefix")
add_subdirectory(zlib)

# Make libzip's find_package(ZLIB) resolve to the in-tree target, including
# for multi-configuration generators where the archive path varies by config.
set(CMAKE_POLICY_DEFAULT_CMP0074 NEW)
set(ZLIB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/zlib" CACHE PATH "Path to zlib sources")
set(ZLIB_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/zlib" CACHE PATH "Path to zlib headers")
set(ZLIB_USE_STATIC_LIBS ON CACHE BOOL "Use the static zlib")
if(NOT TARGET zlibstatic)
    message(FATAL_ERROR "The in-tree zlib static target was not created")
endif()
if(NOT TARGET ZLIB::ZLIB)
    add_library(ZLIB::ZLIB ALIAS zlibstatic)
endif()
set(ZLIB_LIBRARY zlibstatic CACHE STRING "In-tree zlib target")


#
# libzip (zip library for enroute)
#
# We build libzip statically from source on every platform for consistency.
# Enroute only reads ordinary ZIP archives: optional bzip2, LZMA, ZSTD and
# encrypted ZIP backends are not used and would add dependencies or code.
set(LIBZIP_DO_INSTALL OFF CACHE BOOL "Disable libzip installation")
set(BUILD_DOC OFF CACHE BOOL "Disable libzip documentation")
set(BUILD_EXAMPLES OFF CACHE BOOL "Disable libzip examples")
set(BUILD_REGRESS OFF CACHE BOOL "Disable libzip regression tests")
set(BUILD_TOOLS OFF CACHE BOOL "Disable libzip tools")
set(ENABLE_BZIP2 OFF CACHE BOOL "Disable bzip2 support")
set(ENABLE_LZMA OFF CACHE BOOL "Disable xz/lzma support")
set(ENABLE_ZSTD OFF CACHE BOOL "Disable zstd support")
set(ENABLE_COMMONCRYPTO OFF CACHE BOOL "Disable libzip CommonCrypto encryption support")
set(ENABLE_GNUTLS OFF CACHE BOOL "Disable libzip GnuTLS encryption support")
set(ENABLE_MBEDTLS OFF CACHE BOOL "Disable libzip mbedTLS encryption support")
set(ENABLE_OPENSSL OFF CACHE BOOL "Disable libzip encryption support")
set(ENABLE_WINDOWS_CRYPTO OFF CACHE BOOL "Disable Windows crypto support")
# Build libzip statically on every platform. This matches the macOS, Android,
# and iOS configuration and keeps the Linux executable self-contained.
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build static libzip")
add_subdirectory_with_rpath_isolation(libzip)


#
# MapLibre Native Qt (map rendering)
#

set(MLN_QT_WITH_LOCATION ON CACHE BOOL "Build QMapLibreLocation")
# enroute never uses the Qt Widgets bindings. They also require
# Qt6::OpenGLWidgets, which the Android / iOS kits do not ship.
set(MLN_QT_WITH_WIDGETS OFF CACHE BOOL "Do not build QMapLibreWidgets")
# Mobile deployments must keep the core, location module and plugins in the
# application binary/package.
if(ANDROID OR IOS OR CMAKE_SYSTEM_NAME STREQUAL "iOS")
    set(MLN_QT_STATIC ON CACHE BOOL "Build QMapLibre statically on mobile")
else()
    set(MLN_QT_STATIC OFF CACHE BOOL "Build QMapLibre shared on desktop")
endif()
set(MLN_QT_WITH_COVERAGE OFF CACHE BOOL "No code coverage")
set(MLN_QT_WITH_CLANG_TIDY OFF CACHE BOOL "No clang-tidy")
set(MLN_QT_WITH_LTO OFF CACHE BOOL "No link-time optimization")
set(MLN_QT_WITH_INTERNAL_ICU ON CACHE BOOL "Use the bundled ICU")
set(BUILD_TESTING OFF CACHE BOOL "Disable testing for dependencies")
set(MBGL_WITH_QT_DECODERS ON CACHE BOOL "Use builtin decoders")

# MapLibre Native (the vendored core) turns warnings into errors by default; that
# trips over unrelated warnings when compiled from within the enroute tree.
set(MLN_WITH_WERROR OFF CACHE BOOL "Do not treat MapLibre warnings as errors")

# The MapLibre Native Qt tree unconditionally adds its `test/` directory. Those
# test targets are neither needed nor self-contained here. Skip them with an
# add_subdirectory() override; it must be defined right before adding maplibre,
# and since macros only propagate to *child* scopes, everything above this point
# is unaffected.
macro(add_subdirectory dir)
    if(NOT "${dir}" STREQUAL "test")
        _add_subdirectory(${dir} ${ARGN})
    else()
        message(STATUS "Skipping MapLibre test subdirectory: ${dir}")
    endif()
endmacro()

# MapLibre's core install rule references ${CMAKE_SOURCE_DIR}/vendor (the top of
# the enroute tree, not the maplibre submodule). Provide that path via a symlink
# while the install step runs, and remove it afterwards.
install(CODE "
    if(NOT EXISTS \"${CMAKE_SOURCE_DIR}/vendor\")
        execute_process(
            COMMAND \"${CMAKE_COMMAND}\" -E create_symlink
            3rdParty/maplibre-native-qt/vendor
            \"${CMAKE_SOURCE_DIR}/vendor\"
            RESULT_VARIABLE SYMLINK_RESULT)
        if(SYMLINK_RESULT EQUAL 0)
            message(STATUS \"Install: created vendor symlink for MapLibre Native Qt\")
        else()
            message(FATAL_ERROR \"Install: failed to create vendor symlink\")
        endif()
        file(TOUCH \"${CMAKE_BINARY_DIR}/.maplibre-vendor-symlink\")
    endif()
")

# iOS + Xcode: with MLN_QT_STATIC the plugins are OBJECT libraries
# (qtgeoservices_maplibre_init, declarative_locationplugin_maplibre_init), and
# the Xcode generator rejects install(TARGETS ...) rules that list OBJECT
# libraries ("objects may not be installed under Xcode with multiple
# architectures") - a configure-time error that CMAKE_SKIP_INSTALL_RULES cannot
# suppress. iOS builds are never installed anyway: everything is linked into
# the app bundle, so we neutralize the install() calls made inside the maplibre
# subtree. The macro expands in the caller's scope, so CMAKE_CURRENT_SOURCE_DIR
# identifies where install() was called from; calls from anywhere else (the
# vendor symlink rules above, src/, packaging/, ...) are forwarded to the
# original command.
if(IOS AND CMAKE_GENERATOR STREQUAL "Xcode")
    macro(install)
        if(CMAKE_CURRENT_SOURCE_DIR MATCHES "/maplibre-native-qt(/|$)")
            if(NOT _mln_ios_install_skipped)
                message(STATUS "Skipping MapLibre install rules on iOS (Xcode cannot install OBJECT libraries)")
                set(_mln_ios_install_skipped ON)
            endif()
        else()
            _install(${ARGN})
        endif()
    endmacro()
endif()

# Xcode + OBJECT libraries: the Xcode generator renames objects of sources that share
# a file name (layer.cpp, value.cpp, image.cpp, ... exist in several MapLibre
# directories), but $<TARGET_OBJECTS:...> keeps listing the original names (CMake issue
# #22415). Consumers of an OBJECT library, here QMapLibre, then silently miss those
# objects, and linking fails with undefined mbgl:: symbols. Xcode handles static
# libraries correctly, so create MapLibre Native's OBJECT libraries as STATIC ones. Qt's
# own OBJECT libraries (the static plugin initializers) must stay as they are.
if(CMAKE_GENERATOR STREQUAL "Xcode")
    macro(add_library name)
        if("${ARGV1}" STREQUAL "OBJECT" AND "${name}" MATCHES "^mbgl-")
            set(_mbgl_object_library_args ${ARGN})
            list(REMOVE_AT _mbgl_object_library_args 0)
            _add_library(${name} STATIC ${_mbgl_object_library_args})
            unset(_mbgl_object_library_args)
        else()
            _add_library(${name} ${ARGN})
        endif()
    endmacro()
endif()

_add_subdirectory(maplibre-native-qt)

# Clean up the temporary vendor symlink after all install operations.
install(CODE "
    if(EXISTS \"${CMAKE_BINARY_DIR}/.maplibre-vendor-symlink\"
       AND IS_SYMLINK \"${CMAKE_SOURCE_DIR}/vendor\")
        execute_process(
            COMMAND \"${CMAKE_COMMAND}\" -E rm \"${CMAKE_SOURCE_DIR}/vendor\"
            RESULT_VARIABLE REMOVE_RESULT)
        if(REMOVE_RESULT EQUAL 0)
            message(STATUS \"Install: cleaned up vendor symlink\")
        else()
            message(WARNING \"Install: failed to remove vendor symlink\")
        endif()
    endif()
    execute_process(COMMAND \"${CMAKE_COMMAND}\" -E rm -f
                    \"${CMAKE_BINARY_DIR}/.maplibre-vendor-symlink\")
")

# When MapLibre is built in-tree the plugin targets exist as real (non-imported)
# targets, but the QMapLibre:: aliases that the install export would normally
# create are missing. Provide them so that `qmaplibre_location_setup_plugins()`
# and `qt_import_plugins(... geoservices ...)` keep working.
if(TARGET qtgeoservices_maplibre AND NOT TARGET QMapLibre::PluginGeoServices)
    add_library(QMapLibre::PluginGeoServices ALIAS qtgeoservices_maplibre)
endif()
if(TARGET declarative_locationplugin_maplibre AND NOT TARGET QMapLibre::PluginQml)
    add_library(QMapLibre::PluginQml ALIAS declarative_locationplugin_maplibre)
endif()

# Make the qmaplibre_location_setup_plugins() macro available to src/.
include(${CMAKE_CURRENT_SOURCE_DIR}/maplibre-native-qt/src/location/macros.cmake)

# Directory where the in-tree MapLibre QML module (URI "MapLibre") is generated.
# src/CMakeLists.txt passes this to qt_add_qml_module(... IMPORT_PATH ...) so that
# qmlcachegen, qmllint and androiddeployqt's qmlimportscanner can resolve
# "import MapLibre".
set(MLN_QT_PLUGIN_BUILD_DIR
    ${CMAKE_BINARY_DIR}/3rdParty/maplibre-native-qt/src/location/plugins
    CACHE INTERNAL "In-tree MapLibre QML module directory")

# The MapLibre location / plugin targets build their include paths relative to
# ${CMAKE_SOURCE_DIR}/src/core, which resolves to the enroute tree when built
# in-tree. Add the correct directories explicitly.
foreach(_mln_tgt MLNQtCore MLNQtLocation MLNQtWidgets declarative_locationplugin_maplibre qtgeoservices_maplibre)
    if(TARGET ${_mln_tgt})
        target_include_directories(${_mln_tgt} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/maplibre-native-qt/src/core
            ${CMAKE_CURRENT_SOURCE_DIR}/maplibre-native-qt/src/core/style)
    endif()
endforeach()

#
# Desktop development builds: copy the MapLibre geoservices + QML plugins next to
# the executable so the app runs without QML2_IMPORT_PATH / QT_PLUGIN_PATH.
#
function(copy_maplibre_plugins_to_target target_name)
    set(_plugin_build_dir ${MLN_QT_PLUGIN_BUILD_DIR})
    add_custom_command(TARGET ${target_name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${_plugin_build_dir}/geoservices
            $<TARGET_FILE_DIR:${target_name}>/geoservices
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${_plugin_build_dir}/MapLibre
            $<TARGET_FILE_DIR:${target_name}>/MapLibre
        COMMENT "Copying MapLibre geoservices + QML plugins next to ${target_name}")
endfunction()

#
# One-stop plugin setup for an enroute executable, replacing upstream's
# qmaplibre_location_setup_plugins() where MapLibre is built in-tree.
#
# Upstream's macro inspects IMPORTED_LOCATION properties of the plugin targets,
# which only exist when QMapLibre was found via find_package() in a Qt
# installation. With the plugins built in this very tree we know the locations
# directly, so we replicate what the macro does:
#
#  * static MapLibre (Android / iOS): link the plugin targets into the
#    application; qt_import_plugins() takes care of the plugin initialisation.
#  * shared MapLibre (desktop): point QT_QML_IMPORT_PATH at the freshly built
#    MapLibre QML module (qmllint / qmlls) and copy the plugins next to the
#    executable (development runs) or into the bundle (macOS).
#
function(enroute_setup_maplibre_plugins target_name)
    set(_plugin_build_dir ${MLN_QT_PLUGIN_BUILD_DIR})

    # Make the MapLibre QML module visible to qmllint, qmlcachegen and the IDE.
    set_target_properties(${target_name} PROPERTIES QT_QML_IMPORT_PATH "${_plugin_build_dir}")
    list(APPEND QML_IMPORT_PATH "${_plugin_build_dir}")
    list(REMOVE_DUPLICATES QML_IMPORT_PATH)
    set(QML_IMPORT_PATH ${QML_IMPORT_PATH} CACHE STRING "QML import path for Qt Creator")

    if(MLN_QT_STATIC)
        # Android / iOS: the plugins are linked into the application binary;
        # qt_import_plugins() takes care of the plugin initialisation.
        target_link_libraries(${target_name}
            PRIVATE
                QMapLibre::PluginGeoServices
                QMapLibre::PluginQml)
        return()
    endif()

    add_dependencies(${target_name}
        qtgeoservices_maplibre
        declarative_locationplugin_maplibre)

    if(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
        # Mirror the upstream macro: the geoservices plugin goes into the app
        # bundle, the MapLibre QML module into the bundle's qml directory.
        add_custom_command(TARGET ${target_name} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory
                $<TARGET_BUNDLE_DIR:${target_name}>/Contents/PlugIns/geoservices
            COMMAND ${CMAKE_COMMAND} -E copy
                $<TARGET_FILE:qtgeoservices_maplibre>
                $<TARGET_BUNDLE_DIR:${target_name}>/Contents/PlugIns/geoservices/
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                ${_plugin_build_dir}/MapLibre
                $<TARGET_BUNDLE_DIR:${target_name}>/Contents/Resources/qml/MapLibre
            COMMENT "Copying MapLibre plugins into ${target_name}.app"
            VERBATIM)
        set_source_files_properties(${_plugin_build_dir}/MapLibre PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources/qml")
    else()
        copy_maplibre_plugins_to_target(${target_name})
    endif()
endfunction()


#
# Restore the RPATH / pkg-config settings that the dependencies above overwrote.
#
if(DEFINED _SAVED_CMAKE_INSTALL_RPATH)
    set(CMAKE_INSTALL_RPATH "${_SAVED_CMAKE_INSTALL_RPATH}")
endif()
if(DEFINED _SAVED_CMAKE_INSTALL_RPATH_USE_LINK_PATH)
    set(CMAKE_INSTALL_RPATH_USE_LINK_PATH "${_SAVED_CMAKE_INSTALL_RPATH_USE_LINK_PATH}")
endif()
if(DEFINED _SAVED_CMAKE_MACOSX_RPATH)
    set(CMAKE_MACOSX_RPATH "${_SAVED_CMAKE_MACOSX_RPATH}")
endif()
if(DEFINED _SAVED_PKG_CONFIG_RPATH)
    set(PKG_CONFIG_RPATH "${_SAVED_PKG_CONFIG_RPATH}")
endif()
