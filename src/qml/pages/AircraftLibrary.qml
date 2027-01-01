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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"


Page {
    id: page
    title: qsTr("Aircraft Library")
    focus: true

    // Receives active focus when the page becomes current (see main.qml), so the
    // list responds to Return/Enter and Home/End navigation.
    property Item defaultFocusItem: wpList

    // Selection mode, keyed by the names of the library files, see
    // ListSelection
    ListSelection {
        id: rowSelection

        model: libraryProxy
        keyRole: FileLibraryModel.NameRole
    }

    // Called by main.qml for Back and Escape before it pops the page
    function handleBack(): bool {
        return rowSelection.handleBack()
    }

    header: SelectionHeader {
        selection: rowSelection
        selectable: wpList.count > 0
        title: page.title
        emptySelectionTitle: qsTr("Select aircraft")

        selectionActions: [
            SelectionActionButton {
                selection: rowSelection
                text: qsTr("Remove Selected Aircraft…")
                icon.source: "/icons/material/ic_delete.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    removeSelectedDialog.open()
                }
            }
        ]
    }

    FilterField {
        id: textInput

        // Return opens the top hit.
        listView: wpList

        anchors.left: parent.left
        anchors.leftMargin: SafeInsets.left+font.pixelSize
        anchors.right: parent.right
        anchors.rightMargin: SafeInsets.right+font.pixelSize
        anchors.top: parent.top
        anchors.topMargin: page.font.pixelSize
    }

    Pane {

        anchors.top: textInput.bottom
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right

        bottomPadding: page.footer.visible ? 0 : SafeInsets.bottom
        leftPadding: SafeInsets.left
        rightPadding: SafeInsets.right
        topPadding: font.pixelSize

        Component {
            id: entryDelegate

            Item {
                id: entryRow
                required property string name
                required property int index
                // Size from the list, not from parent: the delegate is created
                // and destroyed while it has no parent.
                width: wpList.width
                height: iDel.height

                readonly property bool active: entryRow.name === Navigator.aircraftName

                // Keep keyboard focus on the active aircraft. Deferred on creation,
                // because the view resets currentIndex to 0 after creating delegates.
                function focusIfActive() {
                    if (entryRow.active)
                        wpList.currentIndex = entryRow.index
                }
                onActiveChanged: focusIfActive()
                Component.onCompleted: Qt.callLater(focusIfActive)

                // Return/Enter on the highlighted row triggers its primary action
                // (the trailing menu button stays mouse-only).
                signal clicked()
                onClicked: iDel.clicked()

                // Rounded, so it also frames the buttons
                Rectangle {
                    anchors.fill: parent

                    visible: entryRow.active
                    radius: 8
                    color: entryRow.Material.listHighlightColor
                    border.width: 1
                    border.color: entryRow.Material.hintTextColor
                }

                RowLayout {
                    anchors.fill: parent

                    SelectionCheckBox {
                        selection: rowSelection
                        key: entryRow.name
                    }

                    SwipeToDeleteDelegate {
                        id: iDel
                        Layout.fillWidth: true

                        // Opaque by default, which would hide the frame
                        Material.background: "transparent"

                        // No swipe to delete in selection mode
                        swipe.enabled: !rowSelection.active

                        text: entryRow.name
                        font.weight: entryRow.active ? Font.Bold : Font.Normal
                        icon.source: entryRow.active ? "/icons/material/ic_airplanemode_active.svg"
                                                     : "/icons/material/ic_airplanemode_outline.svg"

                        // Primary action: toggle the selection in selection
                        // mode, select the aircraft otherwise
                        onClicked: {
                            PlatformAdaptor.vibrateBrief()
                            if (rowSelection.active) {
                                rowSelection.toggle(entryRow.name)
                                return
                            }
                            page.selectAircraft(entryRow.name)
                        }

                        // As on the Flight Log page: the delegate's own signal,
                        // so that no click follows on release. Ignore a
                        // cancelled press.
                        onPressAndHold: {
                            if (!iDel.pressed)
                                return
                            PlatformAdaptor.vibrateBrief()
                            rowSelection.startWith(entryRow.name)
                        }

                        swipe.onCompleted: {
                            PlatformAdaptor.vibrateBrief()
                            page.finalFileName = entryRow.name
                            removeDialog.open()
                            // The row is removed from the model if the user confirms.
                            // Otherwise it stays, so return it to its normal position.
                            iDel.swipe.close()
                        }
                    }

                    ToolButton {
                        visible: !rowSelection.active

                        icon.source: "/icons/material/ic_mode_edit.svg"
                        onClicked: {
                            PlatformAdaptor.vibrateBrief()
                            Global.stackView.push("AircraftEditor.qml", {entryName: entryRow.name})
                        }
                    }

                    MenuToolButton {
                        id: cptMenuButton

                        visible: !rowSelection.active

                        menu: AutoSizingMenu {
                            id: cptMenu

                            Action {
                                id: renameAction
                                text: qsTr("Rename…")
                                onTriggered: {
                                    PlatformAdaptor.vibrateBrief()
                                    page.finalFileName = entryRow.name
                                    renameName.text = entryRow.name
                                    renameDialog.open()
                                }

                            } // renameAction

                            Action {
                                id: removeAction
                                text: qsTr("Remove…")
                                onTriggered: {
                                    PlatformAdaptor.vibrateBrief()
                                    page.finalFileName = entryRow.name
                                    removeDialog.open()
                                }
                            } // removeAction
                        } // AutoSizingMenu
                    }
                }
            }
        }

        DecoratedListView {
            id: wpList

            anchors.fill: parent

            clip: true

            model: NameFilterProxyModel {
                id: libraryProxy

                sourceModel: Librarian.aircraftModel
                filter: textInput.filter
            }
            delegate: entryDelegate
        }

        Label {
            anchors.fill: parent

            visible: (wpList.count === 0)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            leftPadding: font.pixelSize*2
            rightPadding: font.pixelSize*2

            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            text: (textInput.filter === "")
                  ? qsTr("<h3>Sorry!</h3><p>No aircraft available. To add an aircraft, tap on 'Add Aircraft' below.</p>")
                  : qsTr("<h3>Sorry!</h3><p>No aircraft match your filter criteria.</p>")
        }

    }

    // Hidden in selection mode, as on the Flight Log page
    footer: Footer {
        visible: !rowSelection.active

        ColumnLayout {
            width: parent.width

            Button {
                flat: true

                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Add Aircraft")
                icon.source: "/icons/material/ic_add_circle.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    newName.text = Librarian.uniqueName(Librarian.Aircraft, qsTr("New Aircraft"))
                    newDialog.open()
                }
            }
        }
    }

    // Name of the library entry that the remove and rename dialogs act on
    property string finalFileName;

    // Aircraft with default values, which new entries start from
    property aircraft newAircraft

    function selectAircraft(name) {
        var errorString = Navigator.selectAircraft(name)
        if (errorString !== "") {
            lbl.text = errorString
            fileError.open()
            return
        }
        Global.toast.doToast(qsTr("Aircraft <strong>%1</strong> is active").arg(name))
    }

    CenteringDialog {
        id: fileError

        modal: true
        title: qsTr("An Error Occurred…")
        standardButtons: Dialog.Ok

        DecoratedScrollView{
            id: sv

            anchors.fill: parent
            contentWidth: availableWidth // Disable horizontal scrolling

            clip: true

            Label {
                id: lbl
                width: fileError.availableWidth
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                onLinkActivated: (link) => {
                    PlatformAdaptor.vibrateBrief()
                    Global.openExternally(link)
                }
            }
        }

    }

    LongTextDialog {
        id: removeDialog

        title: qsTr("Remove from Device?")
        standardButtons: Dialog.No | Dialog.Yes

        text: qsTr("Once the aircraft <strong>%1</strong> is removed, it cannot be restored.").arg(page.finalFileName)

        onAccepted: {
            Librarian.remove(Librarian.Aircraft, page.finalFileName)
            Global.toast.doToast(qsTr("Aircraft removed from device"))
        }
        onRejected: removeDialog.close()

    }

    LongTextDialog {
        id: removeSelectedDialog

        title: qsTr("Remove Selected Aircraft?")
        text: qsTr("Once removed, the selected aircraft cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            // Copy the keys first: the selection loses removed aircraft
            const names = Array.from(rowSelection.keys)
            for (const name of names)
                Librarian.remove(Librarian.Aircraft, name)
            Global.toast.doToast(qsTr("Aircraft removed from device"))
            rowSelection.clear()
        }
    }

    CenteringDialog {
        id: renameDialog

        title: qsTr("Rename Aircraft")
        standardButtons: Dialog.Cancel
        modal: true

        ColumnLayout {
            width: renameDialog.availableWidth

            Label {
                Layout.preferredWidth: renameDialog.availableWidth

                text: qsTr("Enter new name for the aircraft <strong>%1</strong>.").arg(page.finalFileName)
                Layout.fillWidth: true
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            TextInputField {
                id: renameName

                Layout.fillWidth: true
                focus: true

                onAccepted: {
                    PlatformAdaptor.vibrateBrief()
                    renameDialog.doRename()
                }
            }

        }

        footer: DialogButtonBox {
            Button {
                id: renameButton

                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                enabled: (renameName.text !== "") && !(Librarian.exists(Librarian.Aircraft, renameName.text))
                flat: true
                text: qsTr("Rename")
            }
        }

        // Also called from the text field when Return is pressed.
        function doRename() {
            if ((renameName.text !== "") && !Librarian.exists(Librarian.Aircraft, renameName.text)) {
                const errorString = Librarian.rename(Librarian.Aircraft, page.finalFileName, renameName.text)
                renameDialog.close()
                if (errorString !== "") {
                    lbl.text = errorString
                    fileError.open()
                    return
                }
                Global.toast.doToast(qsTr("Aircraft renamed"))
            }
        }
        onAccepted: doRename()
        onRejected: {
            renameDialog.close()
        }
    }

    CenteringDialog {
        id: newDialog

        title: qsTr("Add Aircraft")
        standardButtons: Dialog.Cancel
        modal: true

        ColumnLayout {
            width: newDialog.availableWidth

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter a name for the new aircraft.")
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            TextInputField {
                id: newName

                Layout.fillWidth: true
                focus: true

                onAccepted: {
                    PlatformAdaptor.vibrateBrief()
                    newDialog.doCreate()
                }
            }
        }

        footer: DialogButtonBox {
            Button {
                DialogButtonBox.buttonRole: DialogButtonBox.AcceptRole
                enabled: (newName.text !== "") && !(Librarian.exists(Librarian.Aircraft, newName.text))
                flat: true
                text: qsTr("Add")
            }
        }

        // Also called from the text field when Return is pressed.
        function doCreate() {
            if ((newName.text === "") || Librarian.exists(Librarian.Aircraft, newName.text))
                return
            var name = newName.text
            // Without a callsign, flights are logged without aircraft. Start
            // with the name; the editor, which opens next, can change it.
            page.newAircraft.name = name
            var errorString = Librarian.saveAircraft(name, page.newAircraft)
            newDialog.close()
            if (errorString !== "") {
                lbl.text = errorString
                fileError.open()
                return
            }
            // A first aircraft becomes active right away
            if (Navigator.aircraftName === "")
                Navigator.selectAircraft(name)
            Global.stackView.push("AircraftEditor.qml", {entryName: name})
        }
        onAccepted: doCreate()
        onRejected: newDialog.close()
    }

} // Page
