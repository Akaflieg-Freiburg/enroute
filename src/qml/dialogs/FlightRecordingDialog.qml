/***************************************************************************
 *   Copyright (C) 2026 by Stefan Kebekus                                  *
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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../items"

// Starts or stops flight recording, that is, automatic flight detection.
// Starting asks the user to confirm the aircraft, because the flight entries
// carry its callsign and detection uses its minimum speed.
CenteringDialog {
    id: dlg

    property bool starting: !GlobalSettings.autoFlightDetection
    property bool inFlight: (FlightLog.detectionState === FlightDetector.InFlight)
                            || (FlightLog.detectionState === FlightDetector.LandingPhase)

    title: dlg.starting ? qsTr("Start Flight Recording") : qsTr("Stop Flight Recording?")
    modal: true

    DecoratedScrollView {
        anchors.fill: parent
        contentWidth: availableWidth // Disable horizontal scrolling

        // Delays evaluation and prevents binding loops
        Binding on implicitHeight {
            value: column.implicitHeight
            delayed: true    // Prevent intermediary values from being assigned
        }

        clip: true

        ColumnLayout {
            id: column

            width: dlg.availableWidth

            Label {
                Layout.fillWidth: true

                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: {
                    if (dlg.starting)
                        return qsTr("Takeoffs and landings will be detected and entered into the flight log until you stop recording.")
                    if (dlg.inFlight)
                        return qsTr("A flight is in progress. Stopping now ends the flight, with the current UTC time as landing time.")
                    return qsTr("Takeoffs and landings will no longer be detected.")
                }
            }

            // Google Play requires that the app discloses the use of the location
            // in the background before it starts. On the desktop, nothing changes
            // when the app is in the background.
            Label {
                Layout.fillWidth: true
                Layout.topMargin: dlg.font.pixelSize

                visible: dlg.starting && (Global.isAndroid || Global.isIos)

                wrapMode: Text.Wrap
                textFormat: Text.StyledText
                text: qsTr("While recording is on, the app uses your location in the background, even when you use another app or the screen is off.")
                      + " " + qsTr("The flight log and the GPS tracks are stored on your device. The app does not send them to any server.")
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.topMargin: dlg.font.pixelSize

                visible: dlg.starting

                Label {
                    Layout.fillWidth: true

                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    text: (Navigator.aircraftName === "")
                          ? qsTr("No aircraft selected.")
                          : qsTr("Aircraft: <strong>%1</strong>").arg(Navigator.aircraftName)
                }

                Button {
                    flat: true
                    text: qsTr("Change…")

                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        aircraftSelection.open()
                    }
                }
            }
        }
    }

    // Explicit Cancel button: combining standardButtons with a custom
    // button may drop the standard button
    footer: DialogButtonBox {
        Button {
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
            flat: true
            text: qsTr("Cancel")
        }

        Button {
            DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
            enabled: !dlg.starting || (Navigator.aircraftName !== "")
            flat: true
            text: dlg.starting ? qsTr("Start") : qsTr("Stop")
        }
    }

    onAccepted: {
        PlatformAdaptor.vibrateBrief()
        // What follows changes the values that these properties are bound to.
        // Replace the bindings by the present values, or else the dialog turns
        // into its opposite while it closes.
        const starting = dlg.starting
        const inFlight = dlg.inFlight
        dlg.starting = starting
        dlg.inFlight = inFlight

        if (starting) {
            GlobalSettings.autoFlightDetection = true
            Global.toast.doToast(qsTr("Flight recording started"))
            return
        }
        // End the flight first: switching detection off discards the track
        // of a flight that is still in progress.
        if (inFlight)
            FlightLog.endFlight()
        GlobalSettings.autoFlightDetection = false
        Global.toast.doToast(qsTr("Flight recording stopped"))
    }

    AircraftSelectionDialog {
        id: aircraftSelection

        // Do not cover the page
        onPageRequested: dlg.close()
    }
}
