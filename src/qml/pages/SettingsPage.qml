/***************************************************************************
 *   Copyright (C) 2019-2025 by Stefan Kebekus                             *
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

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Templates as T
import QtQuick.Layouts
import QtTextToSpeech

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"

Page {
    id: settingsPage
    title: qsTr("Settings")


    header: PageHeader {

        height: 60 + SafeInsets.top
        leftPadding: SafeInsets.left
        rightPadding: SafeInsets.right
        topPadding: SafeInsets.top

        ToolButton {
            id: backButton

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            icon.source: "/icons/material/ic_arrow_back.svg"

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                Global.stackView.pop()
            }
        }

        Label {
            id: lbl

            anchors.verticalCenter: parent.verticalCenter

            anchors.left: parent.left
            anchors.leftMargin: 72
            anchors.right: headerMenuToolButton.left

            text: (Global.stackView.currentItem as T.Page).title
            elide: Label.ElideRight
            font.pixelSize: 20
            verticalAlignment: Qt.AlignVCenter
        }

        ToolButton {
            id: headerMenuToolButton

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            icon.source: "/icons/material/ic_info_outline.svg"
            onClicked: {
                PlatformAdaptor.vibrateBrief()
                Global.openManual("forward.html#settings-page")
            }
        }

    }

    DecoratedScrollView {
        anchors.fill: parent
        anchors.bottomMargin: SafeInsets.bottom
        anchors.leftMargin: SafeInsets.left
        anchors.rightMargin: SafeInsets.right

        contentWidth: availableWidth // Disable horizontal scrolling

        clip: true

        GridLayout {
            columns: 2
            width: settingsPage.width - SafeInsets.left - SafeInsets.right

            Item { // Spacer
                Layout.columnSpan: 2
                Layout.preferredHeight: 0.5*settingsPage.font.pixelSize
            }

            Label {
                Layout.leftMargin: settingsPage.font.pixelSize
                Layout.fillWidth: true
                Layout.columnSpan: 2
                text: qsTr("Moving Map")
                font.pixelSize: settingsPage.font.pixelSize*1.2
                font.bold: true
            }

            WordWrappingItemDelegate {
                id: hideUpperAsp
                text: {
                    var secondLineString = ""
                    var altitudeLimit = GlobalSettings.airspaceAltitudeLimit
                    if (!altitudeLimit.isFinite()) {
                        secondLineString = qsTr("Currently showing all airspaces")
                    } else {
                        const airspaceAltitudeLimit = GlobalSettings.airspaceAltitudeLimit
                        const airspaceAltitudeLimitString = Navigator.aircraft.verticalDistanceToString(airspaceAltitudeLimit)
                        secondLineString = qsTr("Currently showing airspaces up to %1").arg(airspaceAltitudeLimitString)
                    }
                    return qsTr("Airspace Altitude Limit") +
                            `<br><font color="#606060" size="2">` +
                            secondLineString +
                            `</font>`

                }
                icon.source: "/icons/material/ic_map.svg"
                Layout.fillWidth: true
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    heightLimitDialog.open()
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Airspace Altitude Limit")
                    helpDialog.text = "<p>"+qsTr("If you never fly higher than 5,000 ft, you will probably not be interested in airspaces that begin above FL100. Enroute Flight Navigation allows you to set an altitude limit to improve the readability of the moving map. Once set, the app will show only airspaces below that limit. Tap on the entry “Airspace Altitude Limit” to set or unset the altitude limit.")+"</p>"
                            +"<p>"+qsTr("Once you set an altitude limit, the moving map will display a little warning (“Airspaces up to 9,500 ft”) to remind you that the moving map does not show all airspaces. The app will automatically increase the limit when your aircraft approaches the altitude limit from below.")+"</p>"
                    helpDialog.open()
                }
            }

            WordWrappingSwitchDelegate {
                id: glidingSectors
                text: qsTr("Gliding Sectors")
                icon.source: "/icons/material/ic_map.svg"
                Layout.fillWidth: true
                Component.onCompleted: {
                    glidingSectors.checked = !GlobalSettings.hideGlidingSectors
                }
                onToggled: {
                    GlobalSettings.hideGlidingSectors = !glidingSectors.checked
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Gliding Sectors")
                    helpDialog.text = "<p>"+qsTr("In regions with high glider traffic, local regulations often allow gliders to fly in airspaces that are otherwise difficult to access, such as control zones. The moving map displays these “Gliding Sectors” in bright yellow. If you are not flying a glider, the gliding sectors are probably not relevant. Hiding the gliding sectors might improve the readability of the moving map.")+"</p>"
                    helpDialog.open()
                }
            }

            // The flight log is hidden in builds without it, see
            // GlobalSettings.flightLogEnabled, and so are its settings.
            //
            // The three switches depend on each other: without detection no
            // track is recorded, and without a recorded track there is no
            // trace to show. A switch that has no effect is disabled and
            // shown as off, whatever its own setting is. The bindings of
            // 'checked' stay in place when the user toggles a switch, and
            // onToggled writes the setting that they read.
            Label {
                Layout.leftMargin: settingsPage.font.pixelSize
                Layout.columnSpan: 2
                visible: GlobalSettings.flightLogEnabled
                text: qsTr("Flight Log")
                font.pixelSize: settingsPage.font.pixelSize*1.2
                font.bold: true
            }

            WordWrappingSwitchDelegate {
                id: autoFlightDetection
                text: qsTr("Automatic Flight Detection")
                icon.source: "/icons/material/ic_flight_log.svg"
                Layout.fillWidth: true
                visible: GlobalSettings.flightLogEnabled
                checked: GlobalSettings.autoFlightDetection
                onToggled: {
                    GlobalSettings.autoFlightDetection = autoFlightDetection.checked
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                visible: GlobalSettings.flightLogEnabled
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Automatic Flight Detection")
                    helpDialog.text = "<p>" + qsTr("When this option is on, Enroute Flight Navigation follows your position, speed and altitude, and writes your flights into the flight log by itself. It enters a flight when you take off, and completes the entry with the landing time and the airfield when you land.") + "</p>"
                            + "<p>" + qsTr("The detection is made for powered aircraft. A takeoff is detected only within 5 km of an airfield that is shown on the moving map, so the maps of the region need to be installed. To tell rolling from flying, the app uses the minimum speed of your aircraft, as set on the page “Aircraft”.") + "</p>"
                            + "<p>" + qsTr("Flights are detected while the app is in front. To have them detected also while you use another app or while the screen is off, switch on “Monitor Flight in Background” in the main menu before the flight.") + "</p>"
                            + "<p>" + qsTr("If you switch this option off during a flight, the app no longer follows that flight. Its entry stays in the flight log with the takeoff time, for you to complete. The track recorded so far is discarded.") + "</p>"
                            + "<p>" + qsTr("Whether this option is on or off, you can always add and edit flights by hand.") + "</p>"
                    helpDialog.open()
                }
            }

            WordWrappingSwitchDelegate {
                id: trackRecording
                text: qsTr("Record GPS Track")
                icon.source: "/icons/material/ic_timeline.svg"
                Layout.fillWidth: true
                visible: GlobalSettings.flightLogEnabled
                enabled: GlobalSettings.autoFlightDetection
                checked: GlobalSettings.autoFlightDetection && GlobalSettings.trackRecording
                onToggled: {
                    GlobalSettings.trackRecording = trackRecording.checked
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                visible: GlobalSettings.flightLogEnabled
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Record GPS Track")
                    helpDialog.text = "<p>" + qsTr("When this option is on, Enroute Flight Navigation records the track of every flight that it detects, from the takeoff roll to the landing, and stores it with the flight. In the flight log, you can show the track of a flight on the moving map and export it as an IGC file.") + "</p>"
                            + "<p>" + qsTr("The track is stored when the flight ends. If this option is off at that moment, no track is kept for the flight.") + "</p>"
                            + "<p>" + qsTr("This option is available while “Automatic Flight Detection” is on.") + "</p>"
                    helpDialog.open()
                }
            }

            WordWrappingSwitchDelegate {
                id: showCurrentFlightTrace
                text: qsTr("Show Live Flight Trace on Map")
                icon.source: "/icons/material/ic_map.svg"
                Layout.fillWidth: true
                visible: GlobalSettings.flightLogEnabled
                enabled: GlobalSettings.autoFlightDetection && GlobalSettings.trackRecording
                checked: GlobalSettings.autoFlightDetection && GlobalSettings.trackRecording && GlobalSettings.showCurrentFlightTrace
                onToggled: {
                    GlobalSettings.showCurrentFlightTrace = showCurrentFlightTrace.checked
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                visible: GlobalSettings.flightLogEnabled
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Show Live Flight Trace on Map")
                    helpDialog.text = "<p>" + qsTr("When this option is on, the moving map shows the track of the flight in progress while it is recorded. If you choose to show the track of an earlier flight on the moving map, the map shows that track instead.") + "</p>"
                            + "<p>" + qsTr("This option is available while “Automatic Flight Detection” and “Record GPS Track” are on.") + "</p>"
                    helpDialog.open()
                }
            }

            Label {
                Layout.leftMargin: settingsPage.font.pixelSize
                Layout.columnSpan: 2
                text: qsTr("User Interface")
                font.pixelSize: settingsPage.font.pixelSize*1.2
                font.bold: true
            }

            WordWrappingItemDelegate {
                id: largeFonts
                text: qsTr("Font Size")
                icon.source: "/icons/material/ic_format_size.svg"
                Layout.fillWidth: true
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    fontSizeDialog.open()
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Font Size")
                    helpDialog.text = "<p>" + qsTr("Use this option to adjust the font size for optimal readability.") + "</p>"
                    helpDialog.open()
                }
            }

            WordWrappingSwitchDelegate {
                id: nightMode
                text: qsTr("Night Mode")
                icon.source: "/icons/material/ic_brightness_3.svg"
                Layout.fillWidth: true
                Component.onCompleted: {
                    nightMode.checked = GlobalSettings.nightMode
                }
                onToggled: {
                    GlobalSettings.nightMode = nightMode.checked
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Night Mode")
                    helpDialog.text = "<p>" + qsTr("The “Night Mode” of Enroute Flight Navigation is similar to the “Dark Mode” found in many other apps. We designed the night mode for pilots performing VFR flights by night, whose eyes have adapted to the darkness. Compared with other apps, you will find that the display is quite dark indeed.") + "</p>"
                    helpDialog.open()
                }
            }

            WordWrappingItemDelegate {
                id: voiceNotifications
                text: qsTr("Voice Notifications")
                icon.source: "/icons/material/ic_speaker_phone.svg"
                Layout.fillWidth: true
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    voiceNotificationDialog.open()
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Voice Notifications")
                    helpDialog.text = "<p>" + qsTr("Pilots should not be looking at their mobile devices for extended periods of time.") + " "
                            + qsTr("<strong>Enroute Flight Navigation</strong> is therefore able to read notification texts in addition to showing them on the screen.") + "</p>"
                            + "<p>" + qsTr("Since we expect that not everybody likes this feature, this button allows switching voice notification on and off.") + "</p>"
                    helpDialog.open()
                }
            }

            WordWrappingItemDelegate {
                id: showAllWarning

                Layout.fillWidth: true
                icon.source: "/icons/material/ic_warning.svg"
                text: qsTr("Show All Warnings")
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    GlobalSettings.alwaysOpenExternalWebsites = false
                    Global.warnNOTAMLocation = true
                    Global.warnMETARPerformance = true
                    Global.showMETARPerformanceExplanation = true
                    Global.toast.doToast(qsTr("Warnings will be shown again."))
                }
                visible: GlobalSettings.alwaysOpenExternalWebsites
                         || !Global.warnNOTAMLocation
                         || !Global.warnMETARPerformance
                         || !Global.showMETARPerformanceExplanation
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                visible: showAllWarning.visible
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Show All Warnings")
                    helpDialog.text = "<p>" + qsTr("This entry is visible if you have previously disabled warnings. Tap on this entry to show all warnings again.") + "</p>"
                    helpDialog.open()
                }
            }

            Label {
                Layout.leftMargin: settingsPage.font.pixelSize
                Layout.columnSpan: 2
                text: qsTr("System")
                font.pixelSize: settingsPage.font.pixelSize*1.2
                font.bold: true
            }

            WordWrappingItemDelegate {
                id: trafficDataReceiverPositioning
                text: {
                    var secondLineString = ""
                    if (GlobalSettings.positioningByTrafficDataReceiver) {
                        secondLineString = qsTr("Currently using traffic data receiver")
                    } else {
                        secondLineString = qsTr("Currently using built-in satnav receiver")
                    }
                    return qsTr("Primary Position Data Source") +
                            `<br><font color="#606060" size="2">` +
                            secondLineString +
                            `</font>`
                }
                icon.source: "/icons/material/ic_satellite.svg"
                Layout.fillWidth: true
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    primaryPositionDataSourceDialog.open()
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Primary Position Data Source")
                    helpDialog.text = "<p>" + qsTr("Enroute Flight Navigation can either use the built-in satnav receiver of your device or a connected traffic receiver as a primary position data source. This setting is essential if your device has reception problems or if you use Enroute Flight Navigation together with a flight simulator.") + "</p>"
                            + "<p>" + qsTr("You will most likely prefer the built-in satnav receiver for actual flight. The built-in receiver provides one position update per second on a typical Android system, while traffic receivers do not always provide timely position updates.") + "</p>"
                            + "<p>" + qsTr("If you use Enroute Flight Navigation together with a flight simulator, you must choose the traffic receiver as a primary position data source. Flight simulators broadcast position information of simulated aircraft via Wi-Fi, using the same protocol that a traffic data receiver would use in a real plane. As long as the built-in satnav receiver is selected and provides a position, all position information provided by your flight simulator is ignored.") + "</p>"
                    helpDialog.open()
                }
            }


            WordWrappingItemDelegate {
                id: trafficDataReceiverConnections
                text: qsTr("Data Connections")
                icon.source: "/icons/material/ic_tap_and_play.svg"
                Layout.fillWidth: true
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    Global.stackView.push("ConnectionManager.qml")
                }
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Data Connections")
                    helpDialog.text = "<p>" + qsTr("Configure data connections to peripheral devices.") + "</p>"
                            + "<p>" + qsTr("Use this item to register traffic data receivers that connect via Bluetooth.") + "</p>"
                    helpDialog.open()
                }
            }

            Label {
                Layout.leftMargin: settingsPage.font.pixelSize
                Layout.columnSpan: 2
                text: qsTr("Help")
                font.pixelSize: settingsPage.font.pixelSize*1.2
                font.bold: true
            }

            WordWrappingItemDelegate {
                Layout.fillWidth: true
                Layout.columnSpan: 2
                icon.source: "/icons/material/ic_info_outline.svg"
                text: qsTr("Connect to a traffic receiver…")
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    Global.openManual("forward.html#senseandavoid")
                }
            }

            WordWrappingItemDelegate {
                Layout.fillWidth: true
                Layout.columnSpan: 2
                icon.source: "/icons/material/ic_info_outline.svg"
                text: qsTr("Connect to a flight simulator…")
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    Global.openManual("forward.html#simulator-tutorial")
                }
            }

            Item { // Spacer
                Layout.columnSpan: 2
                Layout.preferredHeight: 3
            }

        }
    }

    LongTextDialog {
        id: helpDialog

        modal: true

        standardButtons: Dialog.Ok
    }

    CenteringDialog {
        id: fontSizeDialog

        modal: true

        title: qsTr("Font Size")
        standardButtons: Dialog.Ok

        GridLayout {
            width: fontSizeDialog.availableWidth
            columns: 2

            Slider {
                id: fontSlider
                Layout.columnSpan: 2
                Layout.fillWidth: true
                from: 14
                to: 20
                stepSize: 1
                snapMode: Slider.SnapAlways
                value: GlobalSettings.fontSize
                onValueChanged: GlobalSettings.fontSize = fontSlider.value
                onPressedChanged: if (!pressed) PlatformAdaptor.vibrateBrief()
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignLeft
                text: qsTr("Normal")
            }
            Label {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: qsTr("Huge")
            }

        }
    }

    CenteringDialog {
        id: heightLimitDialog

        modal: true
        title: qsTr("Airspace Altitude Limit")
        standardButtons: (slider.from < slider.to) ? Dialog.Ok|Dialog.Cancel : Dialog.Cancel

        // Used internally
        property distance staticDistance

        ColumnLayout {
            width: heightLimitDialog.availableWidth

            Label {
                text: qsTr("Set an altitude limit to improve the readability of the moving map. Once set, the app will show only airspaces below that limit.")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }

            SwitchDelegate {
                id: altLimitCheck
                enabled: slider.from < slider.to
                text: qsTr("Set altitude limit")
                Layout.fillWidth: true
                onClicked: PlatformAdaptor.vibrateBrief()
            }

            Slider {
                id: slider
                Layout.fillWidth: true
                enabled: (from < to) && (altLimitCheck.checked)
                onPressedChanged: if (!pressed) PlatformAdaptor.vibrateBrief()
                from: {
                    var positionInfo = PositionProvider.positionInfo
                    if (!positionInfo.isValid())
                        return GlobalSettings.airspaceAltitudeLimit_min.toFeet()
                    var trueAlt = positionInfo.trueAltitudeAMSL()
                    if (!trueAlt.isFinite())
                        return GlobalSettings.airspaceAltitudeLimit_min.toFeet()

                    var result = 500.0*Math.floor(trueAlt.toFeet()/500.0)
                    if (result < GlobalSettings.airspaceAltitudeLimit_min.toFeet())
                        return GlobalSettings.airspaceAltitudeLimit_min.toFeet()
                    return result
                }
                to: GlobalSettings.airspaceAltitudeLimit_max.toFeet()

                stepSize: 500
            }

            Label {
                enabled: slider.from < slider.to
                text: {
                    if (altLimitCheck.checked) {
                        return qsTr("Show airspaces up to %1 ft / %2 m.").arg(slider.value.toLocaleString()).arg( (slider.value/3.2808).toLocaleString(Qt.locale(),'f',0) )
                    } else {
                        return qsTr("No limit, all airspaces shown")
                    }
                }
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }

            Label {
                visible: slider.from >= slider.to
                text: qsTr("Cannot set reasonable airspace altitude limit because the present own altitude is too high.")
                color: "red"
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }
        }

        onAccepted: {
            if (altLimitCheck.checked) {
                GlobalSettings.airspaceAltitudeLimit = staticDistance.fromFT(slider.value)
            } else {
                GlobalSettings.airspaceAltitudeLimit = staticDistance.fromFT(99999)
            }
        }

        onAboutToShow: {
            altLimitCheck.checked = (GlobalSettings.airspaceAltitudeLimit.toM() < GlobalSettings.airspaceAltitudeLimit_max.toM())
            slider.value = GlobalSettings.lastValidAirspaceAltitudeLimit.toFeet()
        }
    }

    CenteringDialog {
        id: primaryPositionDataSourceDialog

        modal: true
        title: qsTr("Position Data Source")
        standardButtons: Dialog.Ok|Dialog.Cancel

        ColumnLayout {
            width: primaryPositionDataSourceDialog.availableWidth

            Label {
                text: qsTr("Most users will choose the built-in satnav receiver. Choose the traffic data receiver when the satnav receiver of your device has reception problems, or when you use this app together with a flight simulator.")
                Layout.fillWidth: true
                wrapMode: Text.Wrap
            }

            WordWrappingRadioDelegate {
                id: a
                text: qsTr("Built-in Satnav Receiver")
                Layout.fillWidth: true
                checked: !GlobalSettings.positioningByTrafficDataReceiver
                onCheckedChanged: b.checked = !checked
            }

            WordWrappingRadioDelegate {
                id: b
                text: qsTr("Traffic Data Receiver (when available)")
                Layout.fillWidth: true
                onCheckedChanged: a.checked = !checked
            }
        }

        onAboutToShow: {
            a.checked = !GlobalSettings.positioningByTrafficDataReceiver
            b.checked = !a.checked
        }

        onAccepted: GlobalSettings.positioningByTrafficDataReceiver = b.checked

    }

    CenteringDialog {
        id: voiceNotificationDialog

        modal: true
        title: qsTr("Voice Notifications")
        standardButtons: Dialog.Ok|Dialog.Cancel

        DecoratedScrollView {
            anchors.fill: parent
            contentWidth: availableWidth // Disable horizontal scrolling

            // Delays evaluation and prevents binding loops
            Binding on implicitHeight {
                value: col1.implicitHeight
                delayed: true    // Prevent intermediary values from being assigned
            }

            clip: true

            ColumnLayout {
                id: col1
                width: voiceNotificationDialog.availableWidth

                Label {
                    text: qsTr("Choose the category of voice notifications that you would like to hear.")
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                }

                Button {
                    Layout.alignment: Qt.AlignHCenter
                    text: qsTr("Voice Test")
                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        NotificationManager.voiceTest()
                    }
                    enabled: {
                        if (!NotificationManager.speaker)
                            return false
                        if (NotificationManager.speaker.state !== TextToSpeech.Ready)
                            return false
                        return true
                    }
                }

                Label {
                    text: {
                        // Under Android, the speaker is in state "Error", without an error string,
                        // until it is connected to a speech engine
                        if (!NotificationManager.speaker ||
                                (NotificationManager.speaker.state === TextToSpeech.Error && NotificationManager.speaker.errorString() === ""))
                            return `<font color="#606060" size="2">` +
                                    qsTr("Speech engine not yet initialized.") +
                                    `</font>`
                        if (NotificationManager.speaker.state === TextToSpeech.Error)
                            return `<font color="#606060" size="2">` +
                                    qsTr("Error") + ": " + NotificationManager.speaker.errorString() +
                                    `</font>`
                        return ""
                    }
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    visible: text !== ""
                    horizontalAlignment: Text.AlignHCenter
                }

                SwitchDelegate {
                    id: sd1
                    Layout.fillWidth: true
                    onClicked: PlatformAdaptor.vibrateBrief()
                    text: qsTr("Information • Generic")
                }
                SwitchDelegate {
                    id: sd2
                    Layout.fillWidth: true
                    onClicked: PlatformAdaptor.vibrateBrief()
                    text: qsTr("Information • Navigation")
                }
                SwitchDelegate {
                    id: sd3
                    Layout.fillWidth: true
                    onClicked: PlatformAdaptor.vibrateBrief()
                    text: qsTr("Warning • Generic")
                }
                SwitchDelegate {
                    id: sd4
                    Layout.fillWidth: true
                    onClicked: PlatformAdaptor.vibrateBrief()
                    text: qsTr("Warning • Navigation")
                }
                SwitchDelegate {
                    id: sd5
                    Layout.fillWidth: true
                    onClicked: PlatformAdaptor.vibrateBrief()
                    text: qsTr("Alert")
                }
            }
        }

        onAboutToShow: {
            var vn = GlobalSettings.voiceNotifications
            sd1.checked = vn & Notification.Info
            sd2.checked = vn & Notification.Info_Navigation
            sd3.checked = vn & Notification.Warning
            sd4.checked = vn & Notification.Warning_Navigation
            sd5.checked = vn & Notification.Alert
        }

        onAccepted: {
            var vn = 0
            if (sd1.checked)
                vn |= Notification.Info
            if (sd2.checked)
                vn |= Notification.Info_Navigation
            if (sd3.checked)
                vn |= Notification.Warning
            if (sd4.checked)
                vn |= Notification.Warning_Navigation
            if (sd5.checked)
                vn |= Notification.Alert
            GlobalSettings.voiceNotifications = vn
        }


    }

} // Page
