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

import QtQml
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Templates as T
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"

Page {
    id: aircraftPage
    title: qsTr("Aircraft")

    // Required Properties

    // Static objects, used to call static functions
    property speed staticSpeed
    property volumeFlow staticVolumeFlow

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

                icon.source: "/icons/material/ic_more_vert.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    headerMenuX.open()
                }

                AutoSizingMenu {
                    id: headerMenuX
                    cascade: true

                    MenuItem {
                        text: qsTr("View Library…")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            Global.stackView.push("AircraftLibrary.qml")
                        }
                    }

                    MenuItem {
                        text: qsTr("Save to library…")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            dlgLoader.active = false
                            dlgLoader.source = "../dialogs/AircraftSaveDialog.qml"
                            dlgLoader.active = true
                        }
                    }
                }
        }
    }

    DecoratedScrollView {
        id: acftTab
        anchors.fill: parent
        anchors.leftMargin: SafeInsets.left
        anchors.rightMargin: SafeInsets.right
        anchors.bottomMargin: SafeInsets.bottom

        contentWidth: width
        clip: true

        // If virtual keyboard come up, make sure that the focused element is visible
        onHeightChanged: {
            if (ApplicationWindow.activeFocusControl != null) {
                (contentItem as Flickable).contentY = ApplicationWindow.activeFocusControl.y - font.pixelSize
            }
        }

        GridLayout {
            id: aircraftTab
            anchors.left: parent.left
            anchors.leftMargin: acftTab.font.pixelSize
            anchors.right: parent.right
            anchors.rightMargin: acftTab.font.pixelSize

            columns: 4

            // Aircraft
            Label {
                text: qsTr("Aircraft")
                Layout.columnSpan: 4
                Layout.topMargin: font.pixelSize/2
                font.pixelSize: acftTab.font.pixelSize*1.2
                font.bold: true
            }

            Label {
                text: qsTr("Name")
                Layout.alignment: Qt.AlignBaseline
                Layout.topMargin: font.pixelSize/2
            }
            TextInputField {
                id: name
                inputMethodHints: Qt.ImhNoPredictiveText
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                Layout.topMargin: font.pixelSize/2
                KeyNavigation.tab: transponderCode
                placeholderText: qsTr("Callsign")

                onEditingFinished: Navigator.aircraft.name = text
                text: Navigator.aircraft.name
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Name")
                    helpDialog.text = "<p>"
                            + qsTr("Enter the callsign of your aircraft. Together with the Hex ID, the name is used to filter out your own aircraft when receiving traffic data from the Open Glider Network, preventing it from being displayed twice on the map.")
                            + "</p>"
                    helpDialog.open()
                }
            }

            Label {
                text: qsTr("Hex ID")
                Layout.alignment: Qt.AlignBaseline
                Layout.topMargin: font.pixelSize/2
            }
            TextInputField {
                id: transponderCode
                inputMethodHints: Qt.ImhNoPredictiveText
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.topMargin: font.pixelSize/2
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                KeyNavigation.tab: cruiseSpeed
                placeholderText: qsTr("Transponder/FLARM ID")

                onEditingFinished: Navigator.aircraft.transponderCode = text.toUpperCase()
                text: Navigator.aircraft.transponderCode
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Hex ID")
                    helpDialog.text = "<p>"
                            + qsTr("Enter the “ICAO 24-bit address” of your transponder (e.g., “3D1C11”), the “FLARM Radio ID” of your FLARM device (e.g., “3EDE26”) or the “Open Glider Network Source ID” of your aircraft (e.g., “ICA3D1C11”, “FLR123456”). Together with the name, this identifier is used to filter out your own aircraft when receiving traffic data from the Open Glider Network, preventing it from being displayed twice on the map. If you do not use Open Glider Network traffic data, you can leave this field empty.")
                            + "</p><p>"
                            + qsTr("You can enter multiple codes separated by spaces if your aircraft has multiple identifiers. The comparison is case-insensitive.")
                            + "</p>"
                    helpDialog.open()
                }
            }

            CheckBox {
                id: pressureCheckBox

                Layout.columnSpan: 3
                Layout.fillWidth: true

                enabled: Sensors.pressureAltitude.isFinite()
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    if (checked)
                        pressureWarning.open()
                    else
                        Navigator.aircraft.cabinPressureEqualsStaticPressure = false
                }
                checked: Navigator.aircraft.cabinPressureEqualsStaticPressure
                text: qsTr("Use cabin pressure instead of static pressure for pressure altitude calculation.")
                Component.onCompleted: (contentItem as Text).wrapMode = Text.WordWrap
            }
            ToolButton {
                icon.source: "/icons/material/ic_info_outline.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    helpDialog.title = qsTr("Cabin/Altitude Pressure")
                    helpDialog.text = "<p>"
                            + qsTr("If this option is checked, Enroute Flight Navigation will use the pressure sensor of your mobile device to measure the pressure altitude and determine vertical distances to airspaces. This option is only available if your device has a pressure sensor.")
                            + "</p><p>"
                            + qsTr("If available, Enroute Flight Navigation will always use the pressure altitude provided by an external traffic data receiver instead of the pressure altitude calculated from the pressure sensor of your mobile device.")
                            + "</p>"
                    helpDialog.open()
                }
            }

            // Units
            Label {
                text: qsTr("Units")
                Layout.columnSpan: 4
                Layout.topMargin: font.pixelSize/2
                font.pixelSize: acftTab.font.pixelSize*1.2
                font.bold: true
            }

            Label {
                text: qsTr("Horizontal")
                Layout.alignment: Qt.AlignBaseline
            }
            ComboBox {
                id: horizontalUOM
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                KeyNavigation.tab: verticalUOM

                currentIndex: {
                    if (Navigator.aircraft.horizontalDistanceUnit === Aircraft.Kilometer) {
                        return 1
                    }
                    if (Navigator.aircraft.horizontalDistanceUnit === Aircraft.StatuteMile) {
                        return 2
                    }
                    return 0
                }
                onActivated: {
                    PlatformAdaptor.vibrateBrief()
                    Navigator.aircraft.horizontalDistanceUnit = currentIndex
                }

                model: [ qsTr("Nautical Miles"), qsTr("Kilometers"), qsTr("Statute Miles") ]
            }
            Item { }

            Label {
                text: qsTr("Vertical")
                Layout.alignment: Qt.AlignBaseline
            }
            ComboBox {
                id: verticalUOM
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                KeyNavigation.tab: volumeUOM

                currentIndex: {
                    if (Navigator.aircraft.verticalDistanceUnit === Aircraft.Meters) {
                        return 1
                    }
                    return 0
                }
                onActivated: {
                    PlatformAdaptor.vibrateBrief()
                    Navigator.aircraft.verticalDistanceUnit = currentIndex
                }

                model: [ qsTr("Feet"), qsTr("Meters") ]
            }
            Item { }

            Label {
                text: qsTr("Volume")
                Layout.alignment: Qt.AlignBaseline
            }
            ComboBox {
                id: volumeUOM
                Layout.columnSpan: 2
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                KeyNavigation.tab: cruiseSpeed

                currentIndex: {
                    if (Navigator.aircraft.fuelConsumptionUnit === Aircraft.GallonPerHour) {
                        return 1
                    }
                    return 0
                }
                onActivated: {
                    PlatformAdaptor.vibrateBrief()
                    Navigator.aircraft.fuelConsumptionUnit = currentIndex
                }

                model: [ qsTr("Liters"), qsTr("U.S. Gallons") ]
            }
            Item { }

            // True Airspeed
            Label {
                text: qsTr("True Airspeed")
                Layout.columnSpan: 4
                Layout.topMargin: font.pixelSize
                font.pixelSize: acftTab.font.pixelSize*1.2
                font.bold: true
            }

            Label {
                id: colorGlean
                text: qsTr("Cruise")
                Layout.alignment: Qt.AlignBaseline
            }
            TextInputField {
                id: cruiseSpeed
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                KeyNavigation.tab: descentSpeed

                validator: DoubleValidator {
                    bottom: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.minValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.minValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.minValidSpeed.toMPH()
                        }
                    }
                    top: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.maxValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.maxValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.maxValidSpeed.toMPH()
                        }
                    }
                    notation: DoubleValidator.StandardNotation
                }
                inputMethodHints: Global.digitsInputHint | Qt.ImhNoPredictiveText
                // TextField does not emit editingFinished for an empty text, because
                // the validator rejects it. Remove the stored value right away.
                onDisplayTextChanged: {
                    if ((displayText === "") && Navigator.aircraft.cruiseSpeed.isFinite()) {
                        Navigator.aircraft.cruiseSpeed = aircraftPage.staticSpeed.fromKN(NaN)
                    }
                }
                onEditingFinished: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        Navigator.aircraft.cruiseSpeed = aircraftPage.staticSpeed.fromKN(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.Kilometer:
                        Navigator.aircraft.cruiseSpeed = aircraftPage.staticSpeed.fromKMH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.StatuteMile :
                        Navigator.aircraft.cruiseSpeed = aircraftPage.staticSpeed.fromMPH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    }
                }
                color: (acceptableInput ? colorGlean.color : "red")
                text: {
                    if (!Navigator.aircraft.cruiseSpeed.isFinite()) {
                        return ""
                    }
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return Math.round(Navigator.aircraft.cruiseSpeed.toKN()).toString()
                    case Aircraft.Kilometer:
                        return Math.round(Navigator.aircraft.cruiseSpeed.toKMH()).toString()
                    case Aircraft.StatuteMile :
                        return Math.round(Navigator.aircraft.cruiseSpeed.toMPH()).toString()
                    }

                }
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                text: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return "kn";
                    case Aircraft.Kilometer:
                        return "km/h";
                    case Aircraft.StatuteMile :
                        return "mph";
                    }
                }
            }
            Item { }

            Label {
                text: qsTr("Descent")
                Layout.alignment: Qt.AlignBaseline
            }
            TextInputField {
                id: descentSpeed
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                KeyNavigation.tab: minimumSpeed

                validator: DoubleValidator {
                    bottom: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.minValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.minValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.minValidSpeed.toMPH()
                        }
                    }
                    top: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.maxValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.maxValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.maxValidSpeed.toMPH()
                        }
                    }
                    notation: DoubleValidator.StandardNotation

                }
                inputMethodHints: Global.digitsInputHint | Qt.ImhNoPredictiveText
                onDisplayTextChanged: {
                    if ((displayText === "") && Navigator.aircraft.descentSpeed.isFinite()) {
                        Navigator.aircraft.descentSpeed = aircraftPage.staticSpeed.fromKN(NaN)
                    }
                }
                onEditingFinished: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        Navigator.aircraft.descentSpeed = aircraftPage.staticSpeed.fromKN(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.Kilometer:
                        Navigator.aircraft.descentSpeed = aircraftPage.staticSpeed.fromKMH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.StatuteMile :
                        Navigator.aircraft.descentSpeed = aircraftPage.staticSpeed.fromMPH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    }
                }
                color: (acceptableInput ? colorGlean.color : "red")
                text: {
                    if (!Navigator.aircraft.descentSpeed.isFinite()) {
                        return ""
                    }
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return Math.round(Navigator.aircraft.descentSpeed.toKN()).toString()
                    case Aircraft.Kilometer:
                        return Math.round(Navigator.aircraft.descentSpeed.toKMH()).toString()
                    case Aircraft.StatuteMile :
                        return Math.round(Navigator.aircraft.descentSpeed.toMPH()).toString()
                    }
                }
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                text: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return "kn";
                    case Aircraft.Kilometer:
                        return "km/h";
                    case Aircraft.StatuteMile :
                        return "mph";
                    }
                }
            }
            Item { }

            Label {
                text: qsTr("Minimum")
                Layout.alignment: Qt.AlignBaseline
            }
            TextInputField {
                id: minimumSpeed
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                KeyNavigation.tab: fuelConsumption

                validator: DoubleValidator {
                    bottom: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.minValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.minValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.minValidSpeed.toMPH()
                        }
                    }
                    top: {
                        switch(Navigator.aircraft.horizontalDistanceUnit) {
                        case Aircraft.NauticalMile:
                            return Navigator.aircraft.maxValidSpeed.toKN()
                        case Aircraft.Kilometer:
                            return Navigator.aircraft.maxValidSpeed.toKMH()
                        case Aircraft.StatuteMile :
                            return Navigator.aircraft.maxValidSpeed.toMPH()
                        }
                    }
                    notation: DoubleValidator.StandardNotation
                }
                inputMethodHints: Global.digitsInputHint | Qt.ImhNoPredictiveText
                onDisplayTextChanged: {
                    if ((displayText === "") && Navigator.aircraft.minimumSpeed.isFinite()) {
                        Navigator.aircraft.minimumSpeed = aircraftPage.staticSpeed.fromKN(NaN)
                    }
                }
                onEditingFinished: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        Navigator.aircraft.minimumSpeed = aircraftPage.staticSpeed.fromKN(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.Kilometer:
                        Navigator.aircraft.minimumSpeed = aircraftPage.staticSpeed.fromKMH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.StatuteMile :
                        Navigator.aircraft.minimumSpeed = aircraftPage.staticSpeed.fromMPH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    }
                }
                color: (acceptableInput ? colorGlean.color : "red")
                text: {
                    if (!Navigator.aircraft.minimumSpeed.isFinite()) {
                        return ""
                    }
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return Math.round(Navigator.aircraft.minimumSpeed.toKN()).toString()
                    case Aircraft.Kilometer:
                        return Math.round(Navigator.aircraft.minimumSpeed.toKMH()).toString()
                    case Aircraft.StatuteMile :
                        return Math.round(Navigator.aircraft.minimumSpeed.toMPH()).toString()
                    }
                }
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                text: {
                    switch(Navigator.aircraft.horizontalDistanceUnit) {
                    case Aircraft.NauticalMile:
                        return "kn";
                    case Aircraft.Kilometer:
                        return "km/h";
                    case Aircraft.StatuteMile :
                        return "mph";
                    }
                }
            }
            Item { }

            // Fuel Consumption
            Label {
                text: qsTr("Fuel Consumption")
                Layout.columnSpan: 4
                Layout.topMargin: font.pixelSize
                font.pixelSize: acftTab.font.pixelSize*1.2
                font.bold: true
            }

            Label {
                text: qsTr("Cruise")
                Layout.alignment: Qt.AlignBaseline
            }
            TextInputField {
                id: fuelConsumption
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                Layout.minimumWidth: font.pixelSize*5
                KeyNavigation.tab: name
                rightPadding: 30

                validator: DoubleValidator {
                    bottom: {
                        switch(Navigator.aircraft.fuelConsumptionUnit) {
                        case Aircraft.LiterPerHour:
                            return Navigator.aircraft.minValidFuelConsumption.toLPH()
                        case Aircraft.GallonPerHour:
                            return Navigator.aircraft.minValidFuelConsumption.toGPH()
                        }
                    }
                    top: {
                        switch(Navigator.aircraft.fuelConsumptionUnit) {
                        case Aircraft.LiterPerHour:
                            return Navigator.aircraft.maxValidFuelConsumption.toLPH()
                        case Aircraft.GallonPerHour:
                            return Navigator.aircraft.maxValidFuelConsumption.toGPH()
                        }
                    }
                    notation: DoubleValidator.StandardNotation
                }
                // Not Global.digitsInputHint: on Android, ImhDigitsOnly gives a
                // keypad without decimal separator, but values like 7.5 are common
                inputMethodHints: ((Qt.platform.os === "ios") ? Qt.ImhPreferNumbers : Qt.ImhFormattedNumbersOnly) | Qt.ImhNoPredictiveText
                onDisplayTextChanged: {
                    if ((displayText === "") && Navigator.aircraft.fuelConsumption.isFinite()) {
                        Navigator.aircraft.fuelConsumption = aircraftPage.staticVolumeFlow.fromLPH(NaN)
                    }
                }
                onEditingFinished: {
                    switch(Navigator.aircraft.fuelConsumptionUnit) {
                    case Aircraft.LiterPerHour:
                        Navigator.aircraft.fuelConsumption = aircraftPage.staticVolumeFlow.fromLPH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    case Aircraft.GallonPerHour:
                        Navigator.aircraft.fuelConsumption = aircraftPage.staticVolumeFlow.fromGPH(Number.fromLocaleString(Qt.locale(), text))
                        return
                    }
                }
                color: (acceptableInput ? colorGlean.color : "red")
                text: {
                    if (!Navigator.aircraft.fuelConsumption.isFinite()) {
                        return ""
                    }
                    switch(Navigator.aircraft.fuelConsumptionUnit) {
                    case Aircraft.LiterPerHour:
                        return Navigator.aircraft.fuelConsumption.toLPH().toLocaleString(Qt.locale(), 'f', 1)
                    case Aircraft.GallonPerHour:
                        return Navigator.aircraft.fuelConsumption.toGPH().toLocaleString(Qt.locale(), 'f', 1)
                    }
                }
            }
            Label {
                Layout.alignment: Qt.AlignBaseline
                text: {
                    switch(Navigator.aircraft.fuelConsumptionUnit) {
                    case Aircraft.LiterPerHour:
                        return "l/h";
                    case Aircraft.GallonPerHour:
                        return "gal/h";
                    }
                }
            }
            Item { }

            Rectangle {
                Layout.columnSpan: 4
                Layout.preferredHeight: acftTab.font.pixelSize
            }
        }

    }

    Loader {
        id: dlgLoader
        anchors.fill: parent

        onLoaded: {
            var dialog = item as T.Popup
            dialog.modal = true
            dialog.open()
        }
    }

    LongTextDialog {
        id: pressureWarning

        modal: true
        title: qsTr("Flight Safety Warning!")
        text: "<p>"
              + "<strong>" + qsTr("Know what you are doing!") + " </strong>"
              + qsTr("If you enable this option, Enroute Flight Navigation will use the pressure sensor of your mobile device to determine pressure altitude and vertical distances to airspaces.") + " "
              + qsTr("This is safety critical.") + " "
              + "</p>"
              + "<p><ul style='margin-left:-25px;'>"
              + "<li>" + qsTr("The pressure sensor of your device is probably not certified for use in aviation.") + "</li>"
              + "<li>" + qsTr("In typical GA aircraft, cabin pressure is not equal to static pressure.") + " "
              + qsTr("The precise difference depends on factors such as airspeed and configuration of ventilation and heating.") + "</li>"
              + "</ul></p><p>"
              + qsTr("Do not enable this option unless you convinced yourself that the data provided by your sensor is good enough for the intended use.") + " "
              + qsTr("Do not rely on data shown in this app.") + " "
              + qsTr("Always use an approved altimeter to judge vertical distance to airspaces.") + " "
              + "</p>"
              + "<p>"
              + qsTr("We strongly recommend connecting Enroute Flight Navigation to a proper traffic data receiver, such as a FLARM or ADS-B device, that provides static pressure data.")
              + "</p>"
        standardButtons: Dialog.Ok | Dialog.Cancel

        onAccepted: {
            Navigator.aircraft.cabinPressureEqualsStaticPressure = true
        }

        onRejected: {
            pressureCheckBox.checked = false
        }
    }

    LongTextDialog {
        id: helpDialog

        modal: true

        standardButtons: Dialog.Ok
    }

} // Page
