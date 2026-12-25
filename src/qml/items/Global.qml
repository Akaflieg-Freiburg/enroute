/***************************************************************************
 *   Copyright (C) 2023-2026 by Stefan Kebekus                             *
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

pragma Singleton

import QtCore
import QtQuick
import QtQuick.Controls.Material

import akaflieg_freiburg.enroute

Item {
    id: global

    // Objects from main.qml that are needed all over the user interface.
    // They are set from main.qml when the objects have been created.
    property ApplicationWindow appWindow
    property Loader dialogLoader
    property DialogLoader textDialogLoader
    property Drawer drawer
    property Loader privacyWarningLoader
    property StackView stackView
    property Toast toast

    // Platform flags. The platform does not change at run time.
    readonly property bool isAndroid: Qt.platform.os === "android"
    readonly property bool isIos: Qt.platform.os === "ios"
    readonly property bool isAndroidOrIos: isAndroid || isIos
    readonly property bool isDesktop: !isAndroidOrIos

    // Font family for flight instrument readouts. The font files are installed
    // in main.cpp. Only the weights Regular and Bold are available.
    readonly property string instrumentFontFamily: "B612"

    // Open an external web site, or the e-mail app for a "mailto:" link. Asks
    // the user for consent first, unless the user has turned these questions
    // off. The privacy policy promises this, so never call
    // Qt.openUrlExternally() directly. The optional text explains why the site
    // is opened.
    //
    // The warning has a loader of its own because links also appear in dialogs
    // that live in dialogLoader. These must stay open.
    function openExternally(url: string, text = "") {
        if (GlobalSettings.alwaysOpenExternalWebsites) {
            Qt.openUrlExternally(url)
            return
        }
        privacyWarningLoader.active = false
        privacyWarningLoader.setSource(Qt.resolvedUrl("../dialogs/PrivacyWarning.qml"), {url: url, text: text})
        privacyWarningLoader.active = true
    }

    // Open the manual page pageUrl (relative to the manual root). On Android
    // and iOS this uses the in-app viewer (Manual.qml), as does "Read manual"
    // in the main menu; the desktop platforms use the external browser.
    function openManual(pageUrl) {
        if (global.isAndroidOrIos) {
            stackView.push(Qt.resolvedUrl("../pages/Manual.qml"), {"fileName": pageUrl})
            return
        }
        openExternally("https://akaflieg-freiburg.github.io/enrouteManual/"+pageUrl,
                       qsTr("In order to show the manual, <strong>Enroute Flight Navigation</strong> will ask your system to open an external web site hosted by GitHub."))
    }
    property vac currentVAC
    property vac defaultVAC

    // True while the route bar at the top of the moving map has something to
    // show: a visual notification or remaining-route information. Shared by
    // RemainingRouteBar (which collapses on Android when empty) and main.qml
    // (status-bar icon color).
    readonly property bool routeBarHasContent: (NotificationManager.currentVisualNotification !== null)
                                               || (Navigator.remainingRouteInfo.status !== RemainingRouteInfo.NoRoute)
                                               || (Navigator.remainingRouteInfo.note !== "")

    //
    // GUI Warnings
    //
    property bool warnNOTAMLocation: true
    property bool warnMETARPerformance: true
    property bool showMETARPerformanceExplanation: true
    Settings {
        category: "GUIWarnings"
        property alias warnNOTAMLocation: global.warnNOTAMLocation
        property alias warnMETARPerformance: global.warnMETARPerformance
        property alias showMETARPerformanceExplanation: global.showMETARPerformanceExplanation
    }

    //
    // Parameters for the moving map display
    //

    property int mapBearingPolicy: 0
    readonly property int mapBearingPolicyRect: {
        // Rectified version, always returns sane values
        if (!mapBearingPolicy || (mapBearingPolicy < 0) || (mapBearingPolicy > 2)) {
            return MFM.NUp
        }
        return mapBearingPolicy
    }
    onMapBearingPolicyChanged: {
        if (mapBearingPolicy != MFM.UserDefinedBearingUp)
        {
            mapBearingRevertPolicy = mapBearingPolicy
        }

        if (toast) {
            if (global.mapBearingPolicy === MFM.NUp) {
                toast.doToast(qsTr("Map Mode: North Up"))
            } else if (Global.mapBearingPolicy === MFM.TTUp) {
                toast.doToast(qsTr("Map Mode: Track Up"))
            } else {
                toast.doToast(qsTr("Map Mode: User Defined Direction Up"))
            }
        }
    }
    property int mapBearingRevertPolicy: 0
    readonly property int mapBearingRevertPolicyRect: {
        // Rectified version, always returns sane values
        if (!mapBearingRevertPolicy || (mapBearingRevertPolicy < 0) || (mapBearingRevertPolicy > 2)) {
            return MFM.NUp
        }
        return mapBearingRevertPolicy
    }
    property bool followGPS: true
    property real mapZoomLevelMax: 17
    property real mapZoomLevelMin: 7.0001 // When setting 7 precisely, MapBox is looking for tiles of zoom 6, which we do not have…
    property real mapZoomLevel: 12
    readonly property real mapZoomLevelRect: {
        // Rectified version, always returns sane values
        if (!mapZoomLevel || !isFinite(mapZoomLevel) || (mapZoomLevel < mapZoomLevelMin) || (mapZoomLevel > mapZoomLevelMax)) {
            return 12
        }
        return mapZoomLevel
    }
    property real mapBearing: 0
    readonly property real mapBearingRect: {
        // Rectified version, always returns sane values
        if (!mapBearing || !isFinite(mapBearing) || (mapBearing < 0) || (mapBearing > 360)) {
            return 0
        }
        return mapBearing
    }
    property var mapCenter
    readonly property var mapCenterRect: {
        // Rectified version, always returns sane values
        if (!mapCenter || !mapCenter.isValid) {
            return PositionProvider.lastValidCoordinate
        }
        return mapCenter
    }
    // Preferred height of the sideview below the moving map. The SplitView
    // clamps it, so any value is safe.
    property real sideViewHeight: 0
    Settings {
        category: "MovingMap"
        property alias sideViewHeight: global.sideViewHeight
        property alias mapBearingPolicy: global.mapBearingPolicy
        property alias mapBearingRevertPolicy: global.mapBearingRevertPolicy
        property alias mapFollowGPSPolicy: global.followGPS
        property alias mapZoomLevel: global.mapZoomLevel
        property alias mapBearing: global.mapBearing
        property alias mapCenter: global.mapCenter
    }

    //
    // Aviation map color palette
    //
    // Shared by the moving map (FlightMap) and by dialogs that render airspace
    // color legends (e.g. WaypointDescription). The saturated day colors glare on
    // the dark night base map and on dark-themed dialogs, so night mode uses
    // muted, desaturated hues. "airspaceNeutral" is the near-black/near-white
    // color used for TMZ outlines and thin separators that must read on either
    // background.
    //
    readonly property string airspaceBlue:    GlobalSettings.nightMode ? "#4f7bad" : "blue"
    readonly property string airspaceRed:     GlobalSettings.nightMode ? "#c05a52" : "red"
    readonly property string airspaceGreen:   GlobalSettings.nightMode ? "#579f66" : "green"
    readonly property string airspaceYellow:  GlobalSettings.nightMode ? "#b8a63c" : "yellow"
    readonly property string airspaceNeutral: GlobalSettings.nightMode ? "#e0e0e0" : "black"


    //
    // Traffic label colors
    //
    // Shared by the traffic labels on the moving map (TrafficLabel, and the
    // label for nondirectional traffic in FlightMap). By day, the labels are
    // bright chips tinted in the alarm color, with black text; at night, dark
    // chips that keep the alarm tint, with light text. Text and frame colors
    // are set explicitly because the Material theme text color (white in
    // night mode) is unreadable on the tinted backgrounds.
    //
    readonly property color trafficLabelTextColor:  GlobalSettings.nightMode ? "#e0e0e0" : "black"
    readonly property color trafficLabelFrameColor: GlobalSettings.nightMode ? "#e0e0e0" : "black"
    function trafficLabelBackgroundColor(alarmColor) {
        return GlobalSettings.nightMode ? Qt.darker(alarmColor, 2.5) : Qt.lighter(alarmColor, 1.9)
    }


    //
    // UI chrome colors
    //
    // Semantic colors for the application shell (pages, dialogs, the navigation
    // drawer) as opposed to the aviation-map palette above. Both track the
    // night-mode setting, which also drives Material.theme (see
    // +Material/AppWindow.qml), so hardcoding "white"/"black" at call sites is
    // avoided in favor of these roles.
    //
    // "pageBackgroundColor" is the opaque surface painted behind full-page
    // overlay messages (e.g. the "no charts installed" notice) and the
    // "▲ more ▲" fade labels. It is deliberately left to pair with the Material
    // theme's default text color (light in night mode), which is why the two
    // must be flipped together. "dividerColor" is the near-black/near-white hue
    // for thin separators, menu dividers, focus frames and outline borders that
    // must read on either background (cf. airspaceNeutral).
    //
    readonly property color pageBackgroundColor: GlobalSettings.nightMode ? "black" : "white"
    readonly property color dividerColor:        GlobalSettings.nightMode ? "#e0e0e0" : "black"

    // Text and placeholders of invalid input, and error messages. Plain "red"
    // has a contrast below 4.5:1 to the dialogs of either theme (4.0:1 on
    // white, 2.5:1 on the dark dialog surface #424242). These shades keep at
    // least 4.5:1 to pages and dialogs: Red 800 gives 5.6:1 on white, Red 200
    // gives 4.7:1 on #424242. Red 300 would be too dark at night (3.4:1).
    readonly property color errorColor: Material.color(Material.Red, GlobalSettings.nightMode ? Material.Shade200 : Material.Shade800)


    //
    // Hyperlink color
    //
    // Labels with textFormat Text.RichText ignore the linkColor property; Qt
    // renders anchors in the hardcoded default blue, which is unreadable on the
    // night-mode background. Per Qt documentation, the only way to color
    // RichText links is markup inside the text itself. withLinkColor() wraps
    // the content of every anchor in a ready-made HTML string accordingly; use
    // it in the text binding of any RichText label that contains links. The
    // colors below equal the Material accent shades that StyledText labels get
    // via the Material style, so links look the same in both text formats.
    //
    readonly property color linkColor: GlobalSettings.nightMode ? "#f48fb1" : "#e91e63"
    function withLinkColor(html) {
        return html.replace(/<a\s([^>]*)>/g, "<a $1><font color='" + linkColor + "'>")
                   .replace(/<\/a>/g, "</font></a>")
    }

    // Input method hint for number fields. On iOS, ImhDigitsOnly gives the
    // number pad, which iPad shows as a small floating pad; ImhPreferNumbers
    // gives the regular keyboard on its number layer instead.
    readonly property int digitsInputHint: (Qt.platform.os === "ios") ? Qt.ImhPreferNumbers : Qt.ImhDigitsOnly

    // Input method hint for time fields ("hh:mm"). Qt on iOS ignores ImhTime
    // and would show the letter keyboard with word suggestions; ImhPreferNumbers
    // gives the numbers-and-punctuation keyboard (digits, colon, Return). Not on
    // Android: there, ImhPreferNumbers takes precedence over ImhTime and gives a
    // number pad, often without a colon. ImhNoPredictiveText is for iOS; Android
    // ignores it for time fields.
    readonly property int timeInputHint: (Qt.platform.os === "ios") ? (Qt.ImhTime | Qt.ImhPreferNumbers | Qt.ImhNoPredictiveText)
                                                                     : (Qt.ImhTime | Qt.ImhNoPredictiveText)


    //
    // Permissions
    //

    property LocationPermission locationPermission: LocationPermission {
        id: locationPermission

        accuracy: LocationPermission.Precise
        availability: LocationPermission.WhenInUse

        onStatusChanged: PositionProvider.startUpdates()
        Component.onCompleted: PositionProvider.startUpdates()
    }


    //
    // Connections
    //
    Connections {
        target: DemoRunner

        function onRequestFollowGPS(newVal) {
            global.followGPS = newVal
        }

        function onRequestMapBearingPolicy(newBearing) {
            global.mapBearingPolicy = newBearing
        }
    }

}
