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
import QtQuick.Dialogs
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"

Page {
    id: page
    title: qsTr("Flight Route Library")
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
        emptySelectionTitle: qsTr("Select flight routes")

        normalActions: [
            ToolButton {
                id: headerMenuToolButton

                visible: !Global.isIos

                icon.source: "/icons/material/ic_more_vert.svg"
                icon.color: "white"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    headerMenuX.open()
                }

                AutoSizingMenu{
                    id: headerMenuX

                    MenuItem {
                        id: menuImport

                        text: qsTr("Import…")

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            if (Global.isIos) {
                                Global.dialogLoader.active = false
                                Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {
                                                                  title: qsTr("Import files"),
                                                                  text: qsTr("Locate your file in the app 'Files', open the share menu and choose Enroute."),
                                                                  standardButtons: Dialog.Ok})
                                Global.dialogLoader.active = true
                            } else if (Global.isAndroid) {
                                FileExchange.openRouteFilePicker()
                            } else {
                                importFileDialog.open()
                            }
                        }

                        FileDialog {
                            id: importFileDialog

                            acceptLabel: qsTr("Import")
                            rejectLabel: qsTr("Cancel")

                            fileMode: FileDialog.OpenFile

                            // Setting a non-trivial name filter on Android means we cannot select any
                            // files at all.
                            nameFilters: Qt.platform.os === "android" ? undefined : [qsTr("GeoJSON File (*.geojson *.json)"),
                                                                                     qsTr("GPX File (*.gpx)")]

                            onAccepted: {
                                PlatformAdaptor.vibrateBrief()
                                var errorString = Librarian.import(Librarian.Routes, importFileDialog.selectedFile)
                                if (errorString !== "")
                                {
                                    Global.dialogLoader.active = false
                                    Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {
                                                                      title: qsTr("File Import Error"),
                                                                      text: errorString,
                                                                      standardButtons: Dialog.Ok
                                                                  })
                                    Global.dialogLoader.active = true
                                }
                                else
                                {
                                    Global.toast.doToast(qsTr("Flight Route Imported"))
                                }
                            }
                            onRejected: {
                                PlatformAdaptor.vibrateBrief()
                                importFileDialog.close()
                            }
                        }

                    }

                }

            }
        ]

        selectionActions: [
            SelectionActionButton {
                selection: rowSelection
                text: rowSelection.count === 1 ? qsTr("Remove Selected Flight Route…")
                                               : qsTr("Remove Selected Flight Routes…")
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
            id: flightRouteDelegate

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
                    icon.source: "/icons/material/ic_directions.svg"

                    // Primary action: toggle the selection in selection
                    // mode, load the route otherwise
                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        if (rowSelection.active) {
                            rowSelection.toggle(entryRow.name)
                            return
                        }
                        page.finalFileName = entryRow.name
                        if ((Navigator.flightRoute.size > 0) && !Librarian.contains(Navigator.flightRoute))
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

                        // Cascade the submenus. A submenu that replaces its
                        // menu does not take the Android Back key: Back would
                        // close the page instead of the submenu.
                        cascade: true

                        // The 'Save…' submenu applies to Android only. Submenu entries
                        // cannot be hidden declaratively, so remove it on other platforms.
                        Component.onCompleted: if (!Global.isAndroid) cptMenu.removeMenu(saveMenu)

                        AutoSizingMenu {
                            title: Global.isAndroidOrIos ? qsTr("Share…") : qsTr("Export…")

                            MenuItem {
                                text: qsTr("… to GeoJSON file")
                                onTriggered: {
                                    cptMenu.close()
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    var errorString = FileExchange.shareContent(Librarian.get(Librarian.Routes, entryRow.name).toGeoJSON(), "application/geo+json", "geojson", Librarian.get(Librarian.Routes, entryRow.name).suggestedFilename())
                                    if (errorString === "abort") {
                                        Global.toast.doToast(qsTr("Aborted"))
                                        return
                                    }
                                    if (errorString !== "") {
                                        shareErrorDialog.text = errorString
                                        shareErrorDialog.open()
                                        return
                                    }
                                    if (Global.isAndroid)
                                        Global.toast.doToast(qsTr("Flight route shared"))
                                    else if(!Global.isIos)
                                        Global.toast.doToast(qsTr("Flight route exported"))
                                }
                            }

                            MenuItem {
                                text: qsTr("… to GPX file")
                                onTriggered: {
                                    cptMenu.close()
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    var errorString = FileExchange.shareContent(Librarian.get(Librarian.Routes, entryRow.name).toGpx(), "application/gpx+xml", "gpx", Librarian.get(Librarian.Routes, entryRow.name).suggestedFilename())
                                    if (errorString === "abort") {
                                        Global.toast.doToast(qsTr("Aborted"))
                                        return
                                    }
                                    if (errorString !== "") {
                                        shareErrorDialog.text = errorString
                                        shareErrorDialog.open()
                                        return
                                    }
                                    if (Global.isAndroid)
                                        Global.toast.doToast(qsTr("Flight route shared"))
                                    else if (!Global.isIos)
                                        Global.toast.doToast(qsTr("Flight route exported"))
                                }
                            }
                        }

                        AutoSizingMenu {
                            id: saveMenu
                            title: qsTr("Save…")

                            MenuItem {
                                text: qsTr("… to GeoJSON file")
                                onTriggered: {
                                    cptMenu.close()
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    FileExchange.saveContent(Librarian.get(Librarian.Routes, entryRow.name).toGeoJSON(), "application/geo+json", "geojson", Librarian.get(Librarian.Routes, entryRow.name).suggestedFilename())
                                }
                            }

                            MenuItem {
                                text: qsTr("… to GPX file")
                                onTriggered: {
                                    cptMenu.close()
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    FileExchange.saveContent(Librarian.get(Librarian.Routes, entryRow.name).toGpx(), "application/gpx+xml", "gpx", Librarian.get(Librarian.Routes, entryRow.name).suggestedFilename())
                                }
                            }
                        }

                        AutoSizingMenu {
                            title: qsTr("Open in Other App…")
                            enabled: Qt.platform.os !== "ios"

                            MenuItem {
                                text: qsTr("… in GeoJSON format")

                                onTriggered: {
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    var errorString = FileExchange.viewContent(Librarian.get(Librarian.Routes, entryRow.name).toGeoJSON(), "application/geo+json", "geojson", "FlightRoute")
                                    if (errorString !== "") {
                                        shareErrorDialog.text = errorString
                                        shareErrorDialog.open()
                                    } else
                                        Global.toast.doToast(qsTr("Flight route opened in other app"))
                                }
                            }

                            MenuItem {
                                text: qsTr("… in GPX format")

                                onTriggered: {
                                    PlatformAdaptor.vibrateBrief()
                                    highlighted = false

                                    var errorString = FileExchange.viewContent(Librarian.get(Librarian.Routes, entryRow.name).toGpx(), "application/gpx+xml", "gpx", "FlightRoute")
                                    if (errorString !== "") {
                                        shareErrorDialog.text = errorString
                                        shareErrorDialog.open()
                                    } else
                                        Global.toast.doToast(qsTr("Flight route opened in other app"))
                                }
                            }

                        }

                        MenuSeparator { }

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

                } // ToolButton

            }

        }

        DecoratedListView {
            id: wpList

            anchors.fill: parent

            clip: true

            model: NameFilterProxyModel {
                id: libraryProxy

                sourceModel: Librarian.routesModel
                filter: textInput.filter
            }
            delegate: flightRouteDelegate
        }

        Label {
            anchors.fill: parent
            anchors.topMargin: font.pixelSize*2

            visible: (wpList.count === 0)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            leftPadding: font.pixelSize*2
            rightPadding: font.pixelSize*2

            textFormat: Text.StyledText
            wrapMode: Text.Wrap
            text: (textInput.filter === "")
                  ? qsTr("<h3>Sorry!</h3><p>No flight routes available. To add a route here, choose 'Flight Route' from the main menu, edit a route and save it to the library.</p>")
                  : qsTr("<h3>Sorry!</h3><p>No flight routes match your filter criteria.</p>")
        }
    }

    // This is the name of the file that page.openFromLibrary will open
    property string finalFileName;

    function openFromLibrary() {
        var errorString = Navigator.flightRoute.load(Librarian.fullPath(Librarian.Routes, page.finalFileName))
        if (errorString !== "") {
            fileError.text = errorString
            fileError.open()
            return
        }
        Global.toast.doToast( qsTr("Loading flight route <strong>%1</strong>").arg(page.finalFileName) )
        Global.stackView.pop()
    }

    LongTextDialog {
        id: fileError

        title: qsTr("An Error Occurred…")
        standardButtons: Dialog.Ok
    }

    LongTextDialog {
        id: overwriteDialog

        title: qsTr("Overwrite Current Flight Route?")
        standardButtons: Dialog.No | Dialog.Yes

        text: qsTr("Loading the route <strong>%1</strong> will overwrite the current route. Once overwritten, the current flight route cannot be restored.").arg(page.finalFileName)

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

        text: qsTr("Once the flight route <strong>%1</strong> is removed, it cannot be restored.").arg(page.finalFileName)

        onAccepted: {
            Librarian.remove(Librarian.Routes, page.finalFileName)
            Global.toast.doToast(qsTr("Flight route removed from device"))
        }
        onRejected: removeDialog.close()
    }

    LongTextDialog {
        id: removeSelectedDialog

        title: rowSelection.count === 1 ? qsTr("Remove Selected Flight Route?")
                                        : qsTr("Remove Selected Flight Routes?")
        text: rowSelection.count === 1 ? qsTr("Once removed, the selected flight route cannot be restored.")
                                       : qsTr("Once removed, the selected flight routes cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            // Copy the keys first: the selection loses removed routes
            const names = Array.from(rowSelection.keys)
            for (const name of names)
                Librarian.remove(Librarian.Routes, name)
            Global.toast.doToast(names.length === 1 ? qsTr("Flight route removed from device") : qsTr("Flight routes removed from device"))
            rowSelection.clear()
        }
    }

    CenteringDialog {
        id: renameDialog

        title: qsTr("Rename Flight Route")
        standardButtons: Dialog.Cancel
        modal: true

        ColumnLayout {
            width: renameDialog.availableWidth

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter new name for the route <strong>%1</strong>.").arg(page.finalFileName)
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
                enabled: (renameName.text !== "") && !(Librarian.exists(Librarian.Routes, renameName.text))
                flat: true
                text: qsTr("Rename")
            }
        }

        // Also called from the text field when Return is pressed.
        function doRename() {
            if ((renameName.text !== "") && !Librarian.exists(Librarian.Routes, renameName.text)) {
                const errorString = Librarian.rename(Librarian.Routes, page.finalFileName, renameName.text)
                renameDialog.close()
                if (errorString !== "") {
                    fileError.text = errorString
                    fileError.open()
                    return
                }
                Global.toast.doToast(qsTr("Flight route renamed"))
            }
        }
        onAccepted: doRename()
        onRejected: {
            renameDialog.close()
        }
    }

    LongTextDialog {
        id: shareErrorDialog

        title: qsTr("Error Exporting Data…")
        standardButtons: Dialog.Ok
    }

} // Page
