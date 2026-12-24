#
# Flight log feature flag (option FLIGHTLOG in the top-level CMakeLists.txt)
#
# The flight log is work in progress. Its sources (src/flightlog, the Android
# FlightLogService, the flight log QML files and Qt Sql) are always compiled, so
# that all QML references stay valid. The option only decides whether the
# feature is reachable by the user: it sets GlobalSettings.flightLogEnabled
# (hides the menu entry and forces autoFlightDetection to false, which is the
# single choke point for the Android foreground service and for "always"
# location on iOS), and it decides whether the store-facing declarations below
# end up in the generated AndroidManifest.xml and Info.plist.
#

if(FLIGHTLOG)
    message("Enable FLIGHTLOG")
    set(FLIGHTLOG_ANDROID_PERMISSIONS [[  <uses-permission android:name="android.permission.FOREGROUND_SERVICE"/>
  <uses-permission android:name="android.permission.FOREGROUND_SERVICE_LOCATION"/>]])
    set(FLIGHTLOG_ANDROID_SERVICE [[<service
      android:name="de.akaflieg_freiburg.enroute.FlightLogService"
      android:foregroundServiceType="location"
      android:exported="false"/>]])
    set(FLIGHTLOG_ANDROID_BACKGROUND_RUNNING true)
    set(FLIGHTLOG_IOS_BACKGROUND_MODES [[<key>UIBackgroundModes</key>
    <array>
        <string>location</string>
    </array>]])
else()
    set(FLIGHTLOG_ANDROID_PERMISSIONS "")
    set(FLIGHTLOG_ANDROID_SERVICE "")
    set(FLIGHTLOG_ANDROID_BACKGROUND_RUNNING false)
    set(FLIGHTLOG_IOS_BACKGROUND_MODES "")
endif()

#
# Configure files
#

configure_file(config.h.in config.h)
configure_file(flightMap.qrc.in flightMap.qrc)
configure_file(${CMAKE_SOURCE_DIR}/generatedSources/flightMap/flightMap-fonts.qrc.in flightMapFonts.qrc)
configure_file(icons.qrc.in icons.qrc)
configure_file(ressources.qrc.in ressources.qrc)

#
# Set up sources
#

set(SOURCES
    # Ressources
    ${CMAKE_CURRENT_BINARY_DIR}/flightMap.qrc
    ${CMAKE_CURRENT_BINARY_DIR}/icons.qrc

    # Other files
    AndroidManifest.xml.in
    config.h.in
    flightMap.qrc.in
    icons.qrc.in
    README.md
    ressources.qrc.in

    # Header files
    ../3rdParty/KDSingleApplication/src/kdsingleapplication.cpp
    ../3rdParty/KDSingleApplication/src/kdsingleapplication_localsocket.cpp
    ../3rdParty/KDSingleApplication/src/kdsingleapplication.h
    ../3rdParty/KDSingleApplication/src/kdsingleapplication_lib.h
    ../3rdParty/KDSingleApplication/src/kdsingleapplication_localsocket_p.h
    ../3rdParty/sunset/src/sunset.h
    dataManagement/DataManager.h
    dataManagement/Downloadable_Abstract.h
    dataManagement/Downloadable_MultiFile.h
    dataManagement/Downloadable_SingleFile.h
    dataManagement/SSLErrorHandler.h
    fileFormats/CSV.h
    fileFormats/CUB.h
    fileFormats/CUP.h
    fileFormats/DataFileAbstract.h
    fileFormats/FPL.h
    fileFormats/GeoTIFF.h
    fileFormats/MapURL.h
    fileFormats/MBTILES.h
    fileFormats/OpenAir.h
    fileFormats/PLN.h
    fileFormats/TIFF.h
    fileFormats/TripKit.h
    fileFormats/VACCollection.h
    fileFormats/ZipFile.h
    DemoRunner.h
    geomaps/Airspace.h
    geomaps/GeoJSON.h
    geomaps/GeoMapProvider.h
    geomaps/GPX.h
    geomaps/TileHandler.h
    geomaps/TileServer.h
    geomaps/Waypoint.h
    geomaps/WaypointLibrary.h
    geomaps/VAC.h
    geomaps/VACLibrary.h
    GlobalObject.h
    GlobalSettings.h
    FileLibraryModel.h
    Librarian.h
    Sensors.h
    navigation/Aircraft.h
    navigation/Atmosphere.h
    navigation/BaroCache.h
    navigation/Clock.h
    navigation/FlightRoute.h
    flightlog/Flight.h
    flightlog/FlightDetector.h
    flightlog/FlightEdit.h
    flightlog/FlightEditor.h
    flightlog/FlightLog.h
    flightlog/FlightLogBackground.h
    flightlog/FlightLogExportForeFlight.h
    flightlog/FlightLogExportJSON.h
    flightlog/FlightLogModel.h
    flightlog/FlightLogStorage.h
    flightlog/FlightRecorder.h
    flightlog/FlightSession.h
    flightlog/FlightTrack.h
    navigation/Leg.h
    navigation/Navigator.h
    navigation/RemainingRouteInfo.h
    notam/NOTAM.h
    notam/NOTAMList.h
    notam/NOTAMProvider.h
    notification/Notification.h
    notification/Notification_DataUpdateAvailable.h
    notification/Notification_OversizedMap.h
    notification/NotificationManager.h
    platform/FileExchange.h
    platform/FileExchange_Abstract.h
    platform/PlatformAdaptor.h
    platform/PlatformAdaptor_Abstract.h
    positioning/Geoid.h
    positioning/PositionInfo.h
    positioning/PositionInfoSource_Abstract.h
    positioning/PositionInfoSource_Satellite.h
    positioning/PositionProvider.h
    traffic/ConnectionInfo.h
    traffic/ConnectionScanner_Abstract.h
    traffic/ConnectionScanner_Bluetooth.h
    traffic/ConnectionScanner_SerialPort.h
    traffic/FlarmnetDB.h
    traffic/PasswordDB.h
    traffic/TrafficDataSource_Abstract.h
    traffic/TrafficDataSource_AbstractSocket.h
    traffic/TrafficDataSource_BluetoothClassic.h
    traffic/TrafficDataSource_BluetoothLowEnergy.h
    traffic/TrafficDataSource_File.h
    traffic/TrafficDataSource_Ogn.h
    traffic/TrafficDataSource_SerialPort.h
    traffic/TrafficDataSource_Simulate.h
    traffic/TrafficDataSource_Tcp.h
    traffic/TrafficDataSource_Udp.h
    traffic/TrafficDataProvider.h
    traffic/TrafficFactor_Abstract.h
    traffic/TrafficFactor_DistanceOnly.h
    traffic/TrafficFactor_WithPosition.h
    traffic/TrafficFactorData.h
    traffic/TrafficObserver.h
    traffic/TransponderDB.h
    traffic/Warning.h
    units/Angle.h
    units/ByteSize.h
    units/Density.h
    units/Distance.h
    units/Pressure.h
    units/Speed.h
    units/Temperature.h
    units/Timespan.h
    units/Units.h
    units/Volume.h
    units/VolumeFlow.h
    weather/Decoder.h
    weather/DensityAltitude.h
    weather/METAR.h
    weather/Observer.h
    weather/ObserverList.h
    weather/TAF.h
    weather/WeatherDataProvider.h
    weather/Wind.h

    # C++ files
    ../3rdParty/sunset/src/sunset.cpp
    dataManagement/DataManager.cpp
    dataManagement/Downloadable_Abstract.cpp
    dataManagement/Downloadable_MultiFile.cpp
    dataManagement/Downloadable_SingleFile.cpp
    dataManagement/SSLErrorHandler.cpp
    DemoRunner.cpp
    fileFormats/CSV.cpp
    fileFormats/CUB.cpp
    fileFormats/CUP.cpp
    fileFormats/DataFileAbstract.cpp
    fileFormats/FPL.cpp
    fileFormats/GeoTIFF.cpp
    fileFormats/MapURL.cpp
    fileFormats/MBTILES.cpp
    fileFormats/OpenAir.cpp
    fileFormats/PLN.cpp
    fileFormats/TIFF.cpp
    fileFormats/TripKit.cpp
    fileFormats/VACCollection.cpp
    fileFormats/ZipFile.cpp
    geomaps/Airspace.cpp
    geomaps/GeoJSON.cpp
    geomaps/GeoMapProvider.cpp
    geomaps/GPX.cpp
    geomaps/TileHandler.cpp
    geomaps/TileServer.cpp
    geomaps/Waypoint.cpp
    geomaps/WaypointLibrary.cpp
    geomaps/VAC.cpp
    geomaps/VACLibrary.cpp
    GlobalObject.cpp
    GlobalSettings.cpp
    FileLibraryModel.cpp
    Librarian.cpp
    Sensors.cpp
    main.cpp
    navigation/Aircraft.cpp
    navigation/Atmosphere.cpp
    navigation/BaroCache.cpp
    navigation/Clock.cpp
    flightlog/Flight.cpp
    flightlog/FlightDetector.cpp
    flightlog/FlightEdit.cpp
    flightlog/FlightEditor.cpp
    flightlog/FlightLog.cpp
    flightlog/FlightLogBackground.cpp
    flightlog/FlightLogExportForeFlight.cpp
    flightlog/FlightLogExportJSON.cpp
    flightlog/FlightLogModel.cpp
    flightlog/FlightLogStorage.cpp
    flightlog/FlightRecorder.cpp
    flightlog/FlightSession.cpp
    navigation/FlightRoute.cpp
    navigation/FlightRoute_FPL.cpp
    navigation/FlightRoute_GPX.cpp
    navigation/FlightRoute_PLN.cpp
    navigation/Leg.cpp
    navigation/Navigator.cpp
    navigation/RemainingRouteInfo.cpp
    notam/NOTAM.cpp
    notam/NOTAMList.cpp
    notam/NOTAMProvider.cpp
    notification/Notification.cpp
    notification/Notification_DataUpdateAvailable.cpp
    notification/Notification_OversizedMap.cpp
    notification/NotificationManager.cpp
    platform/FileExchange_Abstract.cpp
    platform/PlatformAdaptor_Abstract.cpp
    positioning/Geoid.cpp
    positioning/PositionInfo.cpp
    positioning/PositionInfoSource_Abstract.cpp
    positioning/PositionInfoSource_Satellite.cpp
    positioning/PositionProvider.cpp
    traffic/ConnectionInfo.cpp
    traffic/ConnectionScanner_Abstract.cpp
    traffic/ConnectionScanner_Bluetooth.cpp
    traffic/ConnectionScanner_SerialPort.cpp
    traffic/FlarmnetDB.cpp
    traffic/PasswordDB.cpp
    traffic/TrafficDataSource_Abstract.cpp
    traffic/TrafficDataSource_Abstract_FLARM.cpp
    traffic/TrafficDataSource_Abstract_GDL90.cpp
    traffic/TrafficDataSource_Abstract_XGPS.cpp
    traffic/TrafficDataSource_AbstractSocket.cpp
    traffic/TrafficDataSource_BluetoothClassic.cpp
    traffic/TrafficDataSource_BluetoothLowEnergy.cpp
    traffic/TrafficDataSource_File.cpp
    traffic/TrafficDataSource_Ogn.cpp
    traffic/TrafficDataSource_SerialPort.cpp
    traffic/TrafficDataSource_Simulate.cpp
    traffic/TrafficDataSource_Tcp.cpp
    traffic/TrafficDataSource_Udp.cpp
    traffic/TrafficDataProvider.cpp
    traffic/TrafficDataProvider_BluetoothClassic.cpp
    traffic/TrafficFactor_Abstract.cpp
    traffic/TrafficFactor_DistanceOnly.cpp
    traffic/TrafficFactor_WithPosition.cpp
    traffic/TrafficObserver.cpp
    traffic/TransponderDB.cpp
    traffic/Warning.cpp
    units/Angle.cpp
    units/Density.cpp
    units/Distance.cpp
    units/Pressure.cpp
    units/Speed.cpp
    units/Temperature.cpp
    units/Timespan.cpp
    units/Volume.cpp
    units/VolumeFlow.cpp
    weather/Decoder.cpp
    weather/DensityAltitude.cpp
    weather/METAR.cpp
    weather/Observer.cpp
    weather/ObserverList.cpp
    weather/TAF.cpp
    weather/WeatherDataProvider.cpp
    weather/Wind.cpp
)

#
# We use this macro here to avoid creating extremely large C++ files with binary content
#
if (IOS)
    qt_add_resources(SOURCES
        ${CMAKE_CURRENT_BINARY_DIR}/flightMapFonts.qrc
        ${CMAKE_CURRENT_BINARY_DIR}/ressources.qrc
    )
else()
    qt_add_big_resources(SOURCES
        ${CMAKE_CURRENT_BINARY_DIR}/flightMapFonts.qrc
        ${CMAKE_CURRENT_BINARY_DIR}/ressources.qrc
    )
endif()

#
# Libraries linked into the executable on every platform. Platform-specific
# additions (Widgets, Sensors, SerialPort, WebView, frameworks, …) are appended
# in the per-platform blocks below.
#

set(ENROUTE_COMMON_LIBRARIES
    Qt6::Bluetooth
    Qt6::Concurrent
    Qt6::Core
    Qt6::HttpServer
    Qt6::Positioning
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Sql
    Qt6::Svg
    Qt6::TextToSpeech
    QMapLibre::Location
    enrouteOGN
    libzip::zip
)

#
# Generate Android executable
#

if(ANDROID)
    if (Qt6Core_VERSION VERSION_EQUAL "6.8.1")
        message(FATAL_ERROR "Qt version 6.8.1 is known to have critical errors with multi-architecture Android. Please use a different version.")
    endif()
    if (Qt6Core_VERSION VERSION_EQUAL "6.8.3")
        message(FATAL_ERROR "Qt version 6.8.3 is known to suffer from https://bugreports.qt.io/browse/QTBUG-136077. Please use a different version.")
    endif()
    if(NOT ANDROID_PLATFORM STREQUAL "android-28")
        message(FATAL_ERROR "ANDROID_PLATFORM must be set to android-28, is currently set to " ${ANDROID_PLATFORM})
    endif()

    list(APPEND SOURCES
        platform/FileExchange_Android.h
        platform/FileExchange_Android.cpp
        platform/PlatformAdaptor_Android.h
        platform/PlatformAdaptor_Android.cpp
        android/src/de/akaflieg_freiburg/enroute/FlightLogService.java
        android/src/de/akaflieg_freiburg/enroute/MobileAdaptor.java
        android/src/de/akaflieg_freiburg/enroute/ShareActivity.java
        android/src/de/akaflieg_freiburg/enroute/UsbSerialHelper.java
        android/src/de/akaflieg_freiburg/enroute/UsbConnectionReceiver.java
    )

    # Copy manual and other files into the Android directories
    file(COPY ${CMAKE_SOURCE_DIR}/3rdParty/enrouteManual DESTINATION android/assets PATTERN ".git*" EXCLUDE)
    file(COPY ${CMAKE_SOURCE_DIR}/generatedSources/src/android DESTINATION .)
    file(COPY ${CMAKE_SOURCE_DIR}/src/android DESTINATION .)

    # Configure files
    configure_file(AndroidManifest.xml.in android/AndroidManifest.xml)
    configure_file(${CMAKE_SOURCE_DIR}/3rdParty/material-design-icons/action/drawable-hdpi/ic_info_black_24dp.png ${CMAKE_CURRENT_BINARY_DIR}/android/res/drawable/ic_info.png COPYONLY)
    configure_file(${CMAKE_SOURCE_DIR}/3rdParty/material-design-icons/file/drawable-hdpi/ic_file_download_black_24dp.png ${CMAKE_CURRENT_BINARY_DIR}/android/res/drawable/ic_file_download.png COPYONLY)
    configure_file(${CMAKE_SOURCE_DIR}/3rdParty/material-design-icons/alert/drawable-hdpi/ic_error_black_24dp.png ${CMAKE_CURRENT_BINARY_DIR}/android/res/drawable/ic_error.png COPYONLY)
    configure_file(${CMAKE_SOURCE_DIR}/3rdParty/material-design-icons/alert/drawable-hdpi/ic_warning_black_24dp.png ${CMAKE_CURRENT_BINARY_DIR}/android/res/drawable/ic_warning.png COPYONLY)
    configure_file(android/src/de/akaflieg_freiburg/enroute/ShareActivity.java android/src/de/akaflieg_freiburg/enroute COPYONLY)
    configure_file(android/src/de/akaflieg_freiburg/enroute/MobileAdaptor.java android/src/de/akaflieg_freiburg/enroute COPYONLY)

    # The android target require a few additional variables
    set(ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/android" CACHE INTERNAL "")

    # Compile definitions
    add_compile_definitions(MANUAL_LOCATION="/android_asset/enrouteManual")

    qt_add_executable(${PROJECT_NAME} ${SOURCES} ${ANDROID_EXTRA_SOURCES})
    qt_import_plugins(${PROJECT_NAME}
        INCLUDE_BY_TYPE imageformats Qt::QSvgPlugin Qt::QJpegPlugin Qt::QWebpPlugin  Qt::QTiffPlugin
        INCLUDE_BY_TYPE geoservices QMapLibre::PluginGeoServices
        EXCLUDE_BY_TYPE platforminputcontexts qmltooling multimedia
    )
    target_link_libraries(${PROJECT_NAME}
        PRIVATE
        ${ENROUTE_COMMON_LIBRARIES}
        Qt6::Sensors
        Qt6::SerialPort
        Qt6::WebView
    )
    add_android_openssl_libraries(${PROJECT_NAME})
    enroute_setup_maplibre_plugins(${PROJECT_NAME})
    set_target_properties(${PROJECT_NAME} PROPERTIES
        QT_ANDROID_PACKAGE_NAME "de.akaflieg_freiburg.enroute"
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_BINARY_DIR}/android"
        QT_ANDROID_TARGET_SDK_VERSION 36
        QT_ANDROID_MIN_SDK_VERSION 28
    )

    # Release-only size optimization for our own object code (the Qt libraries are
    # prebuilt and unaffected). ThinLTO + -Oz + dead-code stripping shrink the app's
    # native code and the qmlcachegen-generated C++ without hurting startup.
    #
    # -gline-tables-only emits just function+file+line debug info so AGP's
    # debugSymbolLevel 'FULL' (see android/build.gradle) can symbolicate native crashes
    # in the Play Console, without the variable/type DWARF that would bloat the AAB
    # metadata. The debug info never ships: the on-device .so is stripped by AGP; the
    # symbols stay server-side.
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        set_target_properties(${PROJECT_NAME} PROPERTIES INTERPROCEDURAL_OPTIMIZATION ON)
        target_compile_options(${PROJECT_NAME} PRIVATE -Oz -gline-tables-only -ffunction-sections -fdata-sections)
        target_link_options(${PROJECT_NAME} PRIVATE -Wl,--gc-sections)
    endif()
endif()


#
# Generate Linux executable
#

if (CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND SOURCES
        platform/FileExchange_Linux.h
        platform/FileExchange_Linux.cpp
        platform/PlatformAdaptor_Linux.h
        platform/PlatformAdaptor_Linux.cpp
    )

# Compile definitions
add_compile_definitions(MANUAL_LOCATION="${CMAKE_INSTALL_FULL_DOCDIR}/enrouteManual")

# Add executable and libraries
qt_add_executable(${PROJECT_NAME} ${SOURCES})
target_link_libraries(${PROJECT_NAME}
    PRIVATE
    ${ENROUTE_COMMON_LIBRARIES}
    Qt6::DBus
    Qt6::SerialPort
    Qt6::Widgets
    ${LIBUDEV_LIBRARIES}
)
if (TARGET Qt6::WebView)
    message(STATUS "QtWebView found.")
    target_link_libraries(${PROJECT_NAME}
        PRIVATE
        Qt6::WebView
    )
endif()
target_precompile_headers(${PROJECT_NAME}
    PRIVATE
    <QQmlEngine>
)

enroute_setup_maplibre_plugins(${PROJECT_NAME})

# Install (the executable itself is installed by the shared rule near the end of this file)
install(DIRECTORY ${CMAKE_SOURCE_DIR}/3rdParty/enrouteManual DESTINATION ${CMAKE_INSTALL_DOCDIR} PATTERN ".git*" EXCLUDE)
endif()


#
# Generate macOS executable
#

if (CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(app_icon_macos "${CMAKE_CURRENT_SOURCE_DIR}/macos/enroute.icns")
    set_source_files_properties(${app_icon_macos} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources")

    # qt_add_executable(photosurfaceexample MACOSX_BUNDLE main.cpp ${app_icon_macos})

    list(APPEND SOURCES
        macos/ObjCAdapterMac.h
        macos/ObjCAdapterMac.mm
        platform/FileExchange_MacOS.h
        platform/FileExchange_MacOS.cpp
        platform/PlatformAdaptor_MacOS.h
        platform/PlatformAdaptor_MacOS.cpp
    )

    # Compile definitions
    add_compile_definitions(MANUAL_LOCATION="${CMAKE_INSTALL_FULL_DOCDIR}/enrouteManual")

    # Add executable and libraries
    qt_add_executable(${PROJECT_NAME} MACOSX_BUNDLE ${SOURCES} ${app_icon_macos})
    set(MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")
    set(MACOSX_BUNDLE_BUNDLE_VERSION 2) #MacOS Build Number -> increment manually
    set_target_properties(${PROJECT_NAME} PROPERTIES
        MACOSX_BUNDLE true
        MACOSX_BUNDLE_GUI_IDENTIFIER "de.akafliegfreiburg.enroute"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/macos/Info.plist"
        MACOSX_BUNDLE_ICON_FILE enroute.icns
        MACOSX_BUNDLE_BUNDLE_NAME "Enroute Flight Navigation"
    )

    # Localized Info.plist strings; Ninja copies bundle resources file by file, not as directories
    foreach(lang cs de en es fr it pl)
        target_sources(${PROJECT_NAME} PRIVATE macos/${lang}.lproj/InfoPlist.strings)
        set_source_files_properties(macos/${lang}.lproj/InfoPlist.strings PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources/${lang}.lproj"
        )
    endforeach()

    target_link_libraries(${PROJECT_NAME}
        PRIVATE
        "-framework IOKit"
        "-framework CoreFoundation"
        ${ENROUTE_COMMON_LIBRARIES}
        Qt6::SerialPort
        Qt6::WebView
        Qt6::Widgets
    )
    enroute_setup_maplibre_plugins(${PROJECT_NAME})
endif()


#
# Generate iOS executable
#

if (IOS)
    list(APPEND SOURCES
        platform/FileExchange_iOS.h
        platform/FileExchange_iOS.cpp
        platform/PlatformAdaptor_iOS.h
        platform/PlatformAdaptor_iOS.cpp
        ios/ObjCAdapter.mm
        ios/ObjCAdapter.h
        ios/ObjectiveC.h
        ios/ObjectiveC.m
    )

    # Compile definitions
    add_compile_definitions(MANUAL_LOCATION="${CMAKE_INSTALL_FULL_DOCDIR}/enrouteManual")


    configure_file(ios/Info.plist ios/Info.plist)

    # Add executable and libraries
    qt_add_executable(${PROJECT_NAME} ${SOURCES})
    set(CMAKE_MACOSX_RPATH OFF)
    # The FFmpeg xcframeworks in Qt 6.12's ios_simulator_arm64 kit have no arm64 simulator
    # slice (only arm64 device and x86_64 simulator), so the FFmpeg media plugin cannot be
    # linked there. Leave it out; the Darwin media plugin remains.
    if(CMAKE_OSX_SYSROOT MATCHES "iphonesimulator" AND CMAKE_OSX_ARCHITECTURES STREQUAL "arm64")
        qt_import_plugins(${PROJECT_NAME} EXCLUDE Qt::QFFmpegMediaPlugin)
    else()
        qt_add_ios_ffmpeg_libraries(${PROJECT_NAME})
    endif()
    target_link_libraries(${PROJECT_NAME}
        PRIVATE
        ${ENROUTE_COMMON_LIBRARIES}
        "-framework UserNotifications"
        Qt6::Location
        Qt6::Sensors
        Qt6::WebView
    )
    set_target_properties(${PROJECT_NAME} PROPERTIES
        MACOSX_BUNDLE true
        MACOSX_BUNDLE_GUI_IDENTIFIER ${PRODUCT_BUNDLE_IDENTIFIER}
        XCODE_GENERATE_SCHEME ON
        XCODE_SCHEME_LAUNCH_CONFIGURATION "Release"
        MACOSX_BUNDLE_INFO_PLIST "${CMAKE_CURRENT_BINARY_DIR}/ios/Info.plist"
        # Extended virtual addressing: on devices with at most 3 GB of RAM, iOS gives an
        # app only about 3.4 GB of address space, which the GL driver ran out of (issue
        # #703). The entitlement raises it to about 53 GB.
        XCODE_ATTRIBUTE_CODE_SIGN_ENTITLEMENTS "${CMAKE_CURRENT_SOURCE_DIR}/ios/enroute.entitlements"
    )
    set_source_files_properties(
        PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    enroute_setup_maplibre_plugins(${PROJECT_NAME})
    target_include_directories(${PROJECT_NAME}
        PRIVATE
        ios/mapLibreDependencies
        ios/mapLibreDependencies/optional
        ios/mapLibreDependencies/csscolorparser
        ios/mapLibreDependencies/parsedate
        ios/mapLibreDependencies/nunicode/include
    )

    #Resources
    set(bundle_resources
        "ios/Assets.xcassets"
        "ios/cs.lproj"
        "ios/de.lproj"
        "ios/en.lproj"
        "ios/es.lproj"
        "ios/fr.lproj"
        "ios/it.lproj"
        "ios/pl.lproj"
        ${CMAKE_SOURCE_DIR}/3rdParty/enrouteManual
    )
    target_sources(${PROJECT_NAME} PRIVATE ${bundle_resources})
    set_source_files_properties(${bundle_resources} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources"
    )
    source_group("Resources" FILES ${bundle_resources})

    #Launchscreen
    set_target_properties(${PROJECT_NAME} PROPERTIES QT_IOS_LAUNCH_SCREEN "${CMAKE_CURRENT_SOURCE_DIR}/ios/LaunchScreen.storyboard")

    #Privacy Manifest
    set(privacy_manifest "${CMAKE_CURRENT_SOURCE_DIR}/ios/PrivacyInfo.xcprivacy")
    target_sources("${PROJECT_NAME}" PRIVATE "${privacy_manifest}")
    set_property(TARGET "${PROJECT_NAME}" APPEND PROPERTY RESOURCE "${privacy_manifest}")
endif()

target_include_directories(${PROJECT_NAME}
    PRIVATE
    ${CMAKE_SOURCE_DIR}/3rdParty/KDSingleApplication/src
    ${CMAKE_SOURCE_DIR}/3rdParty/sunset/src
    ${CMAKE_SOURCE_DIR}/3rdParty/GSL/include
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteOGN/lib
    dataManagement
    fileFormats
    flightlog
    geomaps
    navigation
    notam
    notification
    platform
    positioning
    traffic
    ui
    units
    weather
)

set_source_files_properties(qml/items/Global.qml qml/items/SafeInsets.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(${PROJECT_NAME}
    URI akaflieg_freiburg.enroute
    VERSION 1.0
    NO_RESOURCE_TARGET_PATH
    # Where qmllint, qmlcachegen and androiddeployqt find the module MapLibre
    IMPORT_PATH ${ENROUTE_MAPLIBRE_QML_DIR}
    DEPENDENCIES
    QtPositioning
    QtQuick
    QtTextToSpeech
    MapLibre
    QML_FILES
    qml/main.qml
    qml/dialogs/AddBTDeviceDialog.qml
    qml/dialogs/CenteringDialog.qml
    qml/dialogs/ConnectionInfoDialog.qml
    qml/dialogs/LongTextDialog.qml
    qml/dialogs/AircraftSaveDialog.qml
    qml/dialogs/FlightLogEntryEditor.qml
    qml/dialogs/ErrorDialog.qml
    qml/dialogs/FirstRunDialog.qml
    qml/dialogs/FlightRouteSaveDialog.qml
    qml/dialogs/LongTextDialogMD.qml
    qml/dialogs/MetarTafDialog.qml
    qml/dialogs/NotamListDialog.qml
    qml/dialogs/PasswordDialog.qml
    qml/dialogs/PasswordStorageDialog.qml
    qml/dialogs/PrivacyWarning.qml
    qml/dialogs/RenameVACDialog.qml
    qml/dialogs/WaypointDescription.qml
    qml/dialogs/WaypointEditor.qml
    qml/items/AirspaceDelegate.qml
    qml/items/AirspaceTooltip.qml
    qml/items/AppWindow.qml
    qml/items/AutoSizingMenu.qml
    qml/items/DecoratedListView.qml
    qml/items/DecoratedScrollView.qml
    qml/items/DateInput.qml
    qml/items/DegreeInput.qml
    qml/items/DialogLoader.qml
    qml/items/ElevationInput.qml
    qml/items/ExportFormatMenu.qml
    qml/items/FilterField.qml
    qml/items/FlightMap.qml
    qml/items/FlightVector.qml
    qml/items/Footer.qml
    qml/items/Global.qml
    qml/items/Icon.qml
    qml/items/ListSelection.qml
    qml/items/ImportManager.qml
    qml/items/MapButton.qml
    qml/items/MapSet.qml
    qml/items/MenuToolButton.qml
    qml/items/MFM.qml
    qml/items/NavBar.qml
    qml/items/NotificationArea.qml
    qml/items/PixelFilteredCoordinate.qml
    qml/items/NotificationButton.qml
    qml/items/PageHeader.qml
    qml/items/RemainingRouteBar.qml
    qml/items/RouteMenu.qml
    qml/items/SafeInsets.qml
    qml/items/SelectionActionButton.qml
    qml/items/SelectionCheckBox.qml
    qml/items/SelectionHeader.qml
    qml/items/Sideview.qml
    qml/items/StandardHeader.qml
    qml/items/SwipeToDeleteDelegate.qml
    qml/items/TextInputField.qml
    qml/items/Toast.qml
    qml/items/Traffic.qml
    qml/items/TrafficLabel.qml
    qml/items/WaypointDelegate.qml
    qml/items/WordWrappingCheckDelegate.qml
    qml/items/WordWrappingRadioDelegate.qml
    qml/items/WordWrappingItemDelegate.qml
    qml/items/WordWrappingSwitchDelegate.qml
    qml/pages/VAC.qml
    qml/pages/AircraftPage.qml
    qml/pages/AircraftLibrary.qml
    qml/pages/BugReportPage.qml
    qml/pages/ConnectionManager.qml
    qml/pages/DonatePage.qml
    qml/pages/FlightLogPage.qml
    qml/pages/FlightRouteEditor.qml
    qml/pages/FlightRouteLibrary.qml
    qml/pages/InfoPage.qml
    qml/pages/Manual.qml
    qml/pages/DataManagerPage.qml
    qml/pages/MapPage.qml
    qml/pages/Nearby.qml
    qml/pages/ParticipatePage.qml
    qml/pages/Positioning.qml
    qml/pages/PressureAltitude.qml
    qml/pages/PrivacyPage.qml
    qml/pages/SettingsPage.qml
    qml/pages/TrafficReceiver.qml
    qml/pages/WaypointLibraryPage.qml
    qml/pages/Weather.qml
    SOURCES
    ui/DistanceSortProxyModel.h
    ui/DistanceSortProxyModel.cpp
    ui/NameFilterProxyModel.h
    ui/NameFilterProxyModel.cpp
    ui/WaypointSearchModel.h
    ui/WaypointSearchModel.cpp
    ui/ScaleQuickItem.h
    ui/ScaleQuickItem.cpp
    ui/SideviewQuickItem.h
    ui/SideviewQuickItem.cpp
    traffic/TrafficDataProvider_BluetoothLowEnergy.cpp
)

#
# Translations
#

qt_add_lrelease(
    TS_FILES
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_cs.ts
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_de.ts
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_es.ts
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_fr.ts
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_it.ts
    ${CMAKE_SOURCE_DIR}/3rdParty/enrouteText/assets/enroute_pl.ts
    QM_FILES_OUTPUT_VARIABLE qmFiles
)
qt_add_resources(
    ${PROJECT_NAME}
    translations_enroute
    BASE
    ${CMAKE_CURRENT_BINARY_DIR}
    PREFIX
    i18n
    FILES
    ${qmFiles}
)

find_path(Qt6_TRANSLATION_DIR qtbase_de.qm
    HINTS
    ${Qt6Core_DIR}/../../../translations
    /usr/translations
    /usr/share/qt6/translations
    REQUIRED
)
qt_add_resources(${PROJECT_NAME} translations_qt
    BASE
    ${Qt6_TRANSLATION_DIR}
    PREFIX
    i18n
    FILES
    ${Qt6_TRANSLATION_DIR}/qtbase_cs.qm
    ${Qt6_TRANSLATION_DIR}/qtbase_de.qm
    ${Qt6_TRANSLATION_DIR}/qtbase_es.qm
    ${Qt6_TRANSLATION_DIR}/qtbase_fr.qm
    ${Qt6_TRANSLATION_DIR}/qtbase_it.qm
    ${Qt6_TRANSLATION_DIR}/qtbase_pl.qm
    #${Qt6_TRANSLATION_DIR}/qtdeclarative_cs.qm
    ${Qt6_TRANSLATION_DIR}/qtdeclarative_de.qm
    ${Qt6_TRANSLATION_DIR}/qtdeclarative_es.qm
    ${Qt6_TRANSLATION_DIR}/qtdeclarative_fr.qm
    #${Qt6_TRANSLATION_DIR}/qtdeclarative_it.qm
    ${Qt6_TRANSLATION_DIR}/qtdeclarative_pl.qm
)


#
# Install
#

if ((CMAKE_SYSTEM_NAME STREQUAL "Darwin") OR (CMAKE_SYSTEM_NAME STREQUAL "Linux"))
    # Install the executable into "${CMAKE_INSTALL_PREFIX}/bin".
    install(TARGETS ${PROJECT_NAME}
        BUNDLE  DESTINATION .
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    )
endif()

# QMapLibre used to be installed into the Qt kit. The deployment tools would find such an
# old copy there and ship it, in addition to the one that is linked into the app. On
# Android, every build is deployed. On iOS, the old headers and static libraries in the kit
# could get mixed with the ones that are built here.
if ((QTDEPLOY OR ANDROID OR IOS) AND EXISTS "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_QML}/MapLibre")
    message(FATAL_ERROR
        "The Qt kit ${QT6_INSTALL_PREFIX} contains an installed copy of QMapLibre, which could "
        "end up in the app. Remove it, see doc/maplibre.md.")
endif()

if ( QTDEPLOY )
    # Generate the deployment script for the target MyApp.
    qt_generate_deploy_qml_app_script(
        TARGET ${PROJECT_NAME}
        OUTPUT_SCRIPT deploy_script
        NO_UNSUPPORTED_PLATFORM_ERROR
        MACOS_BUNDLE_POST_BUILD
        DEPLOY_TOOL_OPTIONS
        "-sign-for-notarization=DEEDB93E3C9BC425A307D401366E336E732AFA7B"
    )

    # Call the deployment script on "cmake --install".
    install(SCRIPT ${deploy_script})
endif()
