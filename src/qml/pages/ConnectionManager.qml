/***************************************************************************
 *   Copyright (C) 2024 by Stefan Kebekus                                  *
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

import QtQml
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Templates as T
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"

Page {
    id: trafficReceiverPage
    objectName: "TrafficReceiverPage"

    title: qsTr("Data Connections")


    // Receives active focus when the page becomes current (see main.qml), so the
    // list responds to Return/Enter and Home/End navigation.
    property Item defaultFocusItem: connectionList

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
                Global.openManual("forward.html#settingsdataconnections-page")
            }
        }
    }

    DecoratedListView {
        id: connectionList

        anchors.fill: parent
        contentWidth: trafficReceiverPage.availableWidth // Disable horizontal scrolling

        clip: true

        model: TrafficDataProvider.dataSources // qmllint disable unresolved-type

        header: Label {
            height: 2*implicitHeight
            width: parent ? parent.width : 0

            text: qsTr("Traffic Data Receivers")

            leftPadding: trafficReceiverPage.font.pixelSize
            font.pixelSize: trafficReceiverPage.font.pixelSize*1.2
            font.bold: true
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.WordWrap
        }

        delegate: Item {
            id: connectionItem
            required property var model
            width: parent ? parent.width : 0
            height: idel.implicitHeight

            // Return/Enter on the highlighted row triggers its primary action
            // (the trailing menu button stays mouse-only).
            signal clicked()
            onClicked: idel.clicked()

            Rectangle {
                anchors.fill: parent
                color: {
                    if (connectionItem.model.modelData.receivingHeartbeat)
                        return "green"
                    if (connectionItem.model.modelData.errorString !== "")
                        return "red"
                    return "transparent"
                }
                opacity: 0.2
            }

            RowLayout {
                width: parent.width

                WordWrappingItemDelegate {
                    id: idel
                    Layout.fillWidth: true

                    //enabled: model.modelData.canConnect
                    icon.source: connectionItem.model.modelData.icon
                    text: {
                        var sndLine = connectionItem.model.modelData.connectivityStatus
                        if (connectionItem.model.modelData.errorString !== "")
                            sndLine += " • " + qsTr("Error") + ": " + connectionItem.model.modelData.errorString
                        return connectionItem.model.modelData.sourceName + "<br><font size='2'>%1</font>".arg(sndLine)
                    }


                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        Global.dialogLoader.active = false
                        Global.dialogLoader.setSource("../dialogs/ConnectionInfoDialog.qml", {connection: connectionItem.model.modelData})
                        Global.dialogLoader.active = true
                    }
                }

                MenuToolButton {
                    id: cptMenuButton

                    enabled: !connectionItem.model.modelData.canonical

                    menu: AutoSizingMenu {
                        id: cptMenu

                        Action {
                            id: removeAction
                            text: qsTr("Remove…")
                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                Global.toast.doToast( qsTr("Removing Connection: %1").arg(connectionItem.model.modelData.sourceName))
                                TrafficDataProvider.removeDataSource(connectionItem.model.modelData)
                                cptMenu.close()
                            }
                        }
                    }
                }
            }
        }
    }

    footer: Footer {
        ColumnLayout {
            width: parent.width

            Button {
                flat: true

                Layout.alignment: Qt.AlignHCenter
                icon.source: "/icons/material/ic_refresh.svg"
                text: {
                    if (disconnectTimer.running)
                        return qsTr("Disconnecting...")
                    if (connectTimer.running)
                        return qsTr("Reconnecting...")
                    return qsTr("Reconnect")
                }
                enabled: !connectTimer.running
                visible: !TrafficDataProvider.receivingHeartbeat
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    TrafficDataProvider.disconnectFromTrafficReceiver()
                    disconnectTimer.running = true;
                    connectTimer.running = true;
                }
                Timer {
                    id: disconnectTimer
                    interval: 1000
                    onTriggered: TrafficDataProvider.connectToTrafficReceiver()
                }
                Timer {
                    id: connectTimer
                    interval: 2000
                }
            }

            Button {
                id: newConnectionButton

                flat: true

                Layout.alignment: Qt.AlignHCenter
                text: qsTr("New Connection")
                icon.source: "/icons/material/ic_add_circle.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    addMenu.open()
                }

                AutoSizingMenu {
                    id: addMenu

                    Action {
                        text: qsTr("Network/TCP")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            addTCPDialog.open()
                            addMenu.close()
                        }
                    }

                    Action {
                        text: qsTr("Network/UDP")

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            addUDPDialog.open()
                            addMenu.close()
                        }
                    }

                    Action {
                        text: qsTr("Bluetooth")
                        enabled: (Qt.platform.os !== "ios")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            Global.dialogLoader.active = false
                            Global.dialogLoader.setSource("../dialogs/AddBTDeviceDialog.qml", {})
                            Global.dialogLoader.active = true
                            addMenu.close()
                        }
                    }

                    Action {
                        text: qsTr("Serial Port or USB")
                        enabled: (Qt.platform.os !== "ios")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            addSerialPortDialog.open()
                            addMenu.close()
                        }
                    }

                   Action {
                        text: qsTr("Open Glider Network")
                        enabled: !TrafficDataProvider.currentSourceIsInternetService
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            addMenu.close()
                            ognWarning1.open()
                        }
                    }
                }
            }
        }
    }

    // The standard shortcut for "New" (Ctrl+N, ⌘N on macOS). The button is
    // invisible, and the shortcut disabled, while another page covers this one.
    Shortcut {
        enabled: newConnectionButton.visible
        sequences: [StandardKey.New]
        onActivated: newConnectionButton.click()
    }

    LongTextDialog {
        id: ognWarning1
        title: qsTr("Flight Safety Warning!")
        text: "<p>"
              + "<strong>" + qsTr("Know what you are doing!") + " </strong>"
              + qsTr("You are about to add an internet connection to the 'Open Glider Network' as a traffic data source.") + " "
              + qsTr("While OGN data can be useful in certain scenarios, we recommend against using traffic data from internet services in real flight.")
              + "</p>"
              + "<p><ul style='margin-left:-25px;'>"
              + "<li>" + qsTr("Internet connectivity is not reliable in flight. Even when flying over populated areas, expect the internet connection to fail for about half of the time.") + "</li>"
              + "<li>" + qsTr("Experience shows that data is frequently laggy and often outdated.") + "</li>"
              + "<li>" + qsTr("You will not be visible to others.") + "</li>"
              + "</ul></p>"
              + "<p>"
              + qsTr("We strongly feel that no responsible pilot should ever fly without a proper traffic data receiver, such as a FLARM or ADS-B device.")
              + "</p>"

        standardButtons: Dialog.Ok | Dialog.Cancel

        onAccepted: {
            ognWarning2.open()
        }

        onRejected: PlatformAdaptor.vibrateBrief()
    }

    LongTextDialog {
        id: ognWarning2
        title: qsTr("Privacy Warning")
        text: "<p>"
              + qsTr("You are about to add an internet connection to the 'Open Glider Network' as a traffic data source.") + " "
              + qsTr("When using this service, <strong>Enroute Flight Navigation</strong> will send your position data to servers of the Open Glider Network at regular intervals.") + " "
              + qsTr("If no recent position is available, the app sends the center of the map shown in the app instead.") + " "
              + qsTr("We do not control these servers. We do not know what data they collect.") + " "
              + qsTr("Use these services only if you agree to the data handling practices of the Open Glider Network.")
              + "</p>"

        standardButtons: Dialog.Ok | Dialog.Cancel

        onAccepted: {
            var resultString = TrafficDataProvider.addDataSource_OGN()
            if (resultString !== "")
            {
                ltd.text = resultString
                ltd.open()
                return
            }
            Global.toast.doToast( qsTr("Adding OGN Connection") )
        }

        onRejected: PlatformAdaptor.vibrateBrief()
    }

    LongTextDialog {
        id: ltd
        title: qsTr("Error Adding Connection")
        standardButtons: Dialog.Ok
    }

    CenteringDialog {
        id: addUDPDialog

        modal: true
        title: qsTr("Add UDP Connection")
        standardButtons: Dialog.Cancel|Dialog.Ok

        onAboutToShow: mtf.text = ""

        GridLayout {
            width: addUDPDialog.availableWidth
            columns: 2

            Label {
                text: qsTr("Please enter the port used by your traffic data receiver.")
                      + " "
                      + qsTr("This is a number between 0 and 65535.")
                wrapMode: Text.WordWrap
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }

            Label {
                text: qsTr("Port")
            }
            TextInputField {
                id: mtf
                focus: true
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                inputMethodHints: Global.digitsInputHint
                validator: IntValidator {
                    bottom: 0
                    top: 65535
                }
                onAcceptableInputChanged: {
                    addUDPDialog.standardButton(DialogButtonBox.Ok).enabled = acceptableInput
                }
                onAccepted: addUDPDialog.accepted()
            }
        }

        onAccepted: {
            var resultString = TrafficDataProvider.addDataSource_UDP(Number(mtf.text))
            if (resultString !== "")
            {
                ltd.text = resultString
                ltd.open()
                return
            }
            Global.toast.doToast( qsTr("Adding UDP Connection: Port %1").arg(mtf.text) )
            addUDPDialog.close()
        }

    }

    CenteringDialog {
        id: addTCPDialog

        modal: true
        title: qsTr("Add TCP Connection")
        standardButtons: Dialog.Cancel|Dialog.Ok

        onAboutToShow: {
            host.text = ""
            port.text = ""
            binding.target = addTCPDialog.standardButton(DialogButtonBox.Ok)
        }

        GridLayout {
            width: addUDPDialog.availableWidth
            columns: 2

            Label {
                text: qsTr("Please enter the host name and port number used by your traffic data receiver.")
                      + " "
                      + qsTr("The host is typically an IPv4 address of the form '192.168.4.1', but can be any internet address.")
                      + " "
                      + qsTr("The port is a number between 0 and 65535.")
                wrapMode: Text.WordWrap
                Layout.columnSpan: 2
                Layout.fillWidth: true
            }

            Label {
                text: qsTr("Host")
            }
            TextInputField {
                id: host
                focus: true
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
            }

            Label {
                text: qsTr("Port")
            }
            TextInputField {
                id: port
                focus: true
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignBaseline
                inputMethodHints: Global.digitsInputHint
                validator: IntValidator {
                    bottom: 0
                    top: 65535
                }
                onAccepted: addTCPDialog.accepted()
            }
        }

        Binding {
            id: binding
            property: "enabled"
            value: (host.text !== "") && port.acceptableInput
        }

        onAccepted: {
            var resultString = TrafficDataProvider.addDataSource_TCP(host.text, Number(port.text))
            if (resultString !== "")
            {
                ltd.text = resultString
                ltd.open()
                return
            }
            Global.toast.doToast( qsTr("Adding TCP Connection to %1, Port %2").arg(host.text).arg(port.text) )
            addTCPDialog.close()
        }

    }

    CenteringDialog {
        id: addSerialPortDialog

        modal: true
        title: qsTr("Add Serial Port Connection")
        standardButtons: Dialog.Cancel

        // Focus the port list on open, so Return/Enter and Home/End work.
        defaultFocusItem: serialPortList

        Component.onCompleted: ConnectionScanner_SerialPort.start()

        ColumnLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true

                text: qsTr("No Device Found")
                visible: (ConnectionScanner_SerialPort.connectionInfos.length === 0)
                wrapMode: Text.Wrap
            }

            DecoratedListView {
                id: serialPortList

                Layout.fillHeight: true
                Layout.fillWidth: true
                Layout.preferredHeight: contentHeight

                clip: true

                model: ConnectionScanner_SerialPort.connectionInfos

                delegate: WordWrappingItemDelegate {
                    required property var model
                    width: addSerialPortDialog.availableWidth

                    enabled: model.modelData.canConnect && !TrafficDataProvider.hasDataSource_SerialPort(model.modelData.host)
                    icon.source: model.modelData.icon
                    text: model.modelData.description

                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        var resultString = TrafficDataProvider.addDataSource(model.modelData)
                        if (resultString !== "")
                        {
                            ltd.text = resultString
                            ltd.open()
                            return
                        }
                        Global.toast.doToast( qsTr("Adding Connection: %1").arg(model.modelData.name) )
                        addSerialPortDialog.close()
                    }
                }
            }

            Button {
                Layout.alignment: Qt.AlignHCenter

                text: qsTr("Scan for Devices")

                icon.source: "/icons/material/ic_settings_ethernet.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    ConnectionScanner_SerialPort.start()
                }
            }
        }

    }
}
