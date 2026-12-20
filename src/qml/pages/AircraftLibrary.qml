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

        bottomPadding: SafeInsets.bottom
        leftPadding: SafeInsets.left
        rightPadding: SafeInsets.right
        topPadding: font.pixelSize

        Component {
            id: entryDelegate

            RowLayout {
                id: entryRow
                required property string name
                // Size from the list, not from parent: the delegate is created
                // and destroyed while it has no parent.
                width: wpList.width
                Layout.fillWidth: true
                height: iDel.height

                // Return/Enter on the highlighted row triggers its primary action
                // (the trailing menu button stays mouse-only).
                signal clicked()
                onClicked: iDel.clicked()

                SelectionCheckBox {
                    selection: rowSelection
                    key: entryRow.name
                }

                SwipeToDeleteDelegate {
                    id: iDel
                    Layout.fillWidth: true

                    // No swipe to delete in selection mode
                    swipe.enabled: !rowSelection.active

                    text: entryRow.name
                    icon.source: "/icons/material/ic_airplanemode_active.svg"

                    // Primary action: toggle the selection in selection
                    // mode, load the aircraft otherwise
                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        if (rowSelection.active) {
                            rowSelection.toggle(entryRow.name)
                            return
                        }
                        page.finalFileName = entryRow.name
                        if (!Librarian.contains(Navigator.aircraft))
                            overwriteDialog.open()
                        else
                            page.openFromLibrary()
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
                  ? qsTr("<h3>Sorry!</h3><p>No aircraft available. To add an aircraft here, choose 'Aircraft' from the main menu, and save the current aircraft to the library.</p>")
                  : qsTr("<h3>Sorry!</h3><p>No aircraft match your filter criteria.</p>")
        }

    }

    // This is the name of the file that page.openFromLibrary will open
    property string finalFileName;

    function openFromLibrary() {
        var acft = Navigator.aircraft.clone() // Get a copy of the current aircraft that we can modify and write back
        var errorString = acft.loadFromJSON(Librarian.fullPath(Librarian.Aircraft, finalFileName))
        if (errorString !== "") {
            lbl.text = errorString
            fileError.open()
            return
        }
        Navigator.aircraft = acft
        Global.toast.doToast( qsTr("Loading aircraft <strong>%1</strong>").arg(finalFileName) )
        Global.stackView.pop()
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
        id: overwriteDialog

        title: qsTr("Overwrite Current Aircraft?")
        standardButtons: Dialog.No | Dialog.Yes

        text: qsTr("Loading the aircraft <strong>%1</strong> will overwrite the current aircraft. Once overwritten, the current aircraft cannot be restored.").arg(page.finalFileName)

        onAccepted: {
            page.openFromLibrary()
        }
        onRejected: {
            overwriteDialog.close()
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
                Layout.preferredWidth: overwriteDialog.availableWidth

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
                Librarian.rename(Librarian.Aircraft, page.finalFileName, renameName.text)
                renameDialog.close()
                Global.toast.doToast(qsTr("Aircraft renamed"))
            }
        }
        onAccepted: doRename()
        onRejected: {
            renameDialog.close()
        }
    }

} // Page
