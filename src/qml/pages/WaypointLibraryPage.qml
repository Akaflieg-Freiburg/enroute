/***************************************************************************
 *   Copyright (C) 2022-2025 by Stefan Kebekus                             *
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

import QtPositioning
import QtQuick
import QtQuick.Controls.Material
import QtQuick.Dialogs
import QtQuick.Layouts

import akaflieg_freiburg.enroute

import "../dialogs"
import "../items"

Page {
    id: page
    title: qsTr("Waypoint Library")
    focus: true

    // Receives active focus when the page becomes current (see main.qml), so the
    // list responds to Return/Enter and Home/End navigation.
    property Item defaultFocusItem: wpList

    // Selection mode, keyed by the identities of the library entries, see
    // ListSelection. Outside selection mode, the ⋮ menu exports or clears the
    // whole library.
    ListSelection {
        id: rowSelection

        model: wpProxy
        keyRole: WaypointLibrary.EntryIdRole
    }

    // Called by main.qml for Back and Escape before it pops the page
    function handleBack(): bool {
        return rowSelection.handleBack()
    }

    // Shares (Android, iOS) or exports (desktop) the selected waypoints, as
    // "geojson" or "gpx". Leaves selection mode on success.
    function shareSelection(format) {
        const errorString = format === "gpx"
                          ? FileExchange.shareContent(WaypointLibrary.toGpx(rowSelection.keys), "application/gpx+xml", "gpx", qsTr("Waypoints"))
                          : FileExchange.shareContent(WaypointLibrary.toGeoJSON(rowSelection.keys), "application/geo+json", "geojson", qsTr("Waypoints"))
        if (errorString === "abort") {
            Global.toast.doToast(qsTr("Aborted"))
            return
        }
        if (errorString !== "") {
            shareErrorDialog.text = errorString
            shareErrorDialog.open()
            return
        }
        Global.toast.doToast(Global.isAndroidOrIos ? qsTr("Waypoints shared") : qsTr("Waypoints exported"))
        rowSelection.clear()
    }

    // Saves (Android) the selected waypoints, as "geojson" or "gpx". The
    // result arrives later; ImportManager shows the toast or error.
    function saveSelection(format) {
        if (format === "gpx")
            FileExchange.saveContent(WaypointLibrary.toGpx(rowSelection.keys), "application/gpx+xml", "gpx", qsTr("Waypoints"))
        else
            FileExchange.saveContent(WaypointLibrary.toGeoJSON(rowSelection.keys), "application/geo+json", "geojson", qsTr("Waypoints"))
    }

    header: SelectionHeader {
        selection: rowSelection
        title: page.title
        emptySelectionTitle: qsTr("Select waypoints")

        normalActions: [
            ToolButton {
                id: headerMenuToolButton

                icon.source: "/icons/material/ic_more_vert.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    headerMenuX.open()
                }

                AutoSizingMenu {
                    id: headerMenuX
                    cascade: true

                    // The 'Save…' submenu applies to Android only. Submenu entries
                    // cannot be hidden declaratively, so remove it on other platforms.
                    Component.onCompleted: if (!Global.isAndroid) headerMenuX.removeMenu(saveMenu)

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
                                                                  text: qsTr("Locate your file in the browser, then select 'Open with' from the share menu, and choose Enroute"),
                                                                  standardButtons: Dialog.Ok})
                                Global.dialogLoader.active = true
                            } else if (Global.isAndroid) {
                                FileExchange.openFilePicker("")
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
                            nameFilters: Qt.platform.os === "android" ? undefined : [qsTr("CUP File (*.cup *.txt)"),
                                                                                     qsTr("GeoJSON File (*.geojson *.json)"),
                                                                                     qsTr("GPX File (*.gpx)")]

                            onAccepted: {
                                PlatformAdaptor.vibrateBrief()
                                importFileDialog.close()
                                FileExchange.processFileOpenRequest(importFileDialog.selectedFile)
                            }
                            onRejected: {
                                PlatformAdaptor.vibrateBrief()
                                importFileDialog.close()
                            }
                        }
                    }

                    AutoSizingMenu {
                        title: Qt.platform.os === "android" ? qsTr("Share…") : qsTr("Export…")
                        enabled: WaypointLibrary.waypoints.length > 0

                        MenuItem {
                            text: qsTr("… to GeoJSON file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                var errorString = FileExchange.shareContent(WaypointLibrary.GeoJSON, "application/geo+json", "geojson", qsTr("Waypoint Library"))
                                if (errorString === "abort") {
                                    Global.toast.doToast(qsTr("Aborted"))
                                    return
                                }
                                if (errorString !== "") {
                                    shareErrorDialog.text = errorString
                                    shareErrorDialog.open()
                                    return
                                }
                                if (Global.isAndroidOrIos)
                                    Global.toast.doToast(qsTr("Waypoint library shared"))
                                else
                                    Global.toast.doToast(qsTr("Waypoint library exported"))
                            }
                        }

                        MenuItem {
                            text: qsTr("… to GPX file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                var errorString = FileExchange.shareContent(WaypointLibrary.toGpx(), "application/gpx+xml", "gpx", qsTr("Waypoint Library"))
                                if (errorString === "abort") {
                                    Global.toast.doToast(qsTr("Aborted"))
                                    return
                                }
                                if (errorString !== "") {
                                    shareErrorDialog.text = errorString
                                    shareErrorDialog.open()
                                    return
                                }
                                if (Global.isAndroidOrIos)
                                    Global.toast.doToast(qsTr("Waypoint library shared"))
                                else
                                    Global.toast.doToast(qsTr("Waypoint library exported"))
                            }
                        }
                    }

                    AutoSizingMenu {
                        id: saveMenu
                        title: qsTr("Save…")
                        enabled: WaypointLibrary.waypoints.length > 0

                        MenuItem {
                            text: qsTr("… to GeoJSON file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                FileExchange.saveContent(WaypointLibrary.GeoJSON, "application/geo+json", "geojson", qsTr("Waypoint Library"))
                            }
                        }

                        MenuItem {
                            text: qsTr("… to GPX file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                FileExchange.saveContent(WaypointLibrary.toGpx(), "application/gpx+xml", "gpx", qsTr("Waypoint Library"))
                            }
                        }
                    }

                    AutoSizingMenu {
                        title: qsTr("Open in Other App…")
                        enabled: (Qt.platform.os !== "ios") && (WaypointLibrary.waypoints.length > 0)

                        MenuItem {
                            text: qsTr("… in GeoJSON format")

                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false

                                var errorString = FileExchange.viewContent(WaypointLibrary.GeoJSON, "application/geo+json", "geojson", "WaypointLibrary-%1.geojson")
                                if (errorString !== "") {
                                    shareErrorDialog.text = errorString
                                    shareErrorDialog.open()
                                } else
                                    Global.toast.doToast(qsTr("Waypoint library opened in other app"))
                            }
                        }

                        MenuItem {
                            text: qsTr("… in GPX format")

                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false

                                var errorString = FileExchange.viewContent(WaypointLibrary.toGpx(), "application/gpx+xml", "gpx", "WaypointLibrary-%1.gpx")
                                if (errorString !== "") {
                                    shareErrorDialog.text = errorString
                                    shareErrorDialog.open()
                                } else
                                    Global.toast.doToast(qsTr("Waypoint library opened in other app"))
                            }
                        }

                    }

                    MenuSeparator { }

                    MenuItem {
                        text: qsTr("Clear")
                        enabled: WaypointLibrary.waypoints.length > 0

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            clearDialog.open()
                        }

                    }
                }
            }
        ]

        selectionActions: [
            SelectionActionButton {
                selection: rowSelection
                text: Global.isAndroidOrIos ? qsTr("Share…") : qsTr("Export…")
                icon.source: Global.isAndroidOrIos ? "/icons/material/ic_share.svg" : "/icons/material/ic_file_upload.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    shareFormatMenu.open()
                }

                AutoSizingMenu {
                    id: shareFormatMenu

                    MenuItem {
                        text: qsTr("… to GeoJSON file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.shareSelection("geojson")
                        }
                    }

                    MenuItem {
                        text: qsTr("… to GPX file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.shareSelection("gpx")
                        }
                    }
                }
            },

            SelectionActionButton {
                selection: rowSelection
                visible: Global.isAndroid
                text: qsTr("Save…")
                icon.source: "/icons/material/ic_save.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    saveFormatMenu.open()
                }

                AutoSizingMenu {
                    id: saveFormatMenu

                    MenuItem {
                        text: qsTr("… to GeoJSON file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.saveSelection("geojson")
                        }
                    }

                    MenuItem {
                        text: qsTr("… to GPX file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.saveSelection("gpx")
                        }
                    }
                }
            },

            SelectionActionButton {
                selection: rowSelection
                text: rowSelection.count === 1 ? qsTr("Remove Selected Waypoint…")
                                               : qsTr("Remove Selected Waypoints…")
                icon.source: "/icons/material/ic_delete.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    removeSelectedDialog.open()
                }
            }
        ]
    }

    Component {
        id: waypointDelegate

        RowLayout {
            id: entryRow
            required property waypoint waypoint
            required property string entryId
            width: wpList.width
            height: iDel.height

            // Return/Enter on the highlighted row triggers its primary action
            // (the trailing edit/menu buttons stay mouse-only).
            signal clicked()
            onClicked: iDel.clicked()

            SelectionCheckBox {
                selection: rowSelection
                key: entryRow.entryId
            }

            SwipeToDeleteDelegate {
                id: iDel
                Layout.fillWidth: true

                // No swipe to delete in selection mode
                swipe.enabled: !rowSelection.active

                text: entryRow.waypoint.name
                icon.source: entryRow.waypoint.icon

                // Primary action: toggle the selection in selection mode,
                // show the waypoint otherwise
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    if (rowSelection.active) {
                        rowSelection.toggle(entryRow.entryId)
                        return
                    }
                    waypointDescription.waypoint = entryRow.waypoint
                    waypointDescription.open()
                }

                // As on the Flight Log page: the delegate's own signal, so
                // that no click follows on release. Ignore a cancelled press.
                onPressAndHold: {
                    if (!iDel.pressed)
                        return
                    PlatformAdaptor.vibrateBrief()
                    rowSelection.startWith(entryRow.entryId)
                }

                swipe.onCompleted: {
                    PlatformAdaptor.vibrateBrief()
                    removeDialog.waypoint = entryRow.waypoint
                    removeDialog.open()
                    // The row is removed from the model if the user confirms.
                    // Otherwise it stays, so return it to its normal position.
                    iDel.swipe.close()
                }
            }

            ToolButton {
                id: editButton

                visible: !rowSelection.active

                icon.source: "/icons/material/ic_mode_edit.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    wpEditor.waypoint = entryRow.waypoint
                    wpEditor.open()
                }
            }

            MenuToolButton {
                id: cptMenuButton

                visible: !rowSelection.active

                menu: AutoSizingMenu {
                    id: cptMenu

                    Action {
                        id: removeAction
                        text: qsTr("Remove…")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            removeDialog.waypoint = entryRow.waypoint
                            removeDialog.open()
                        }
                    } // removeAction
                } // AutoSizingMenu

            }

        }

    }


    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: SafeInsets.left
        anchors.rightMargin: SafeInsets.right
        anchors.bottomMargin: page.footer.visible ? 0 : SafeInsets.bottom



        FilterField {
            id: textInput

            // Return opens the top hit.
            listView: wpList

            Layout.fillWidth: true
            Layout.leftMargin: font.pixelSize/2.0
            Layout.rightMargin: font.pixelSize/2.0
        }

        DecoratedListView {
            id: wpList

            Layout.fillWidth: true
            Layout.fillHeight: true

            clip: true

            model: NameFilterProxyModel {
                id: wpProxy

                sourceModel: WaypointLibrary
                filter: textInput.filter
            }

            delegate: waypointDelegate
        }

        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true

            visible: (wpList.count === 0)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            leftPadding: font.pixelSize*2
            rightPadding: font.pixelSize*2

            textFormat: Text.RichText
            wrapMode: Text.Wrap
            text: (textInput.filter === "")
                  ? qsTr("<h3>Sorry!</h3><p>No waypoint available. To add a waypoint here, choose 'Add Waypoint' below or double-tap on a point in the moving map.</p>")
                  : qsTr("<h3>Sorry!</h3><p>No waypoints match your filter.</p>")
        }

    }



    // Hidden in selection mode, as on the Flight Log page
    footer: Footer {
        visible: !rowSelection.active

        ColumnLayout {
            width: parent.width

            Button {
                id: addWPButton

                flat: true

                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Add Waypoint")
                icon.source: "/icons/material/ic_add_circle.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    addWP.open()
                }
            }
        }
    }

    // This is the name of the file that openFromLibrary will open
    property string finalFileName;

    LongTextDialog {
        id: shareErrorDialog

        title: qsTr("Error Exporting Data…")
        standardButtons: Dialog.Ok
    }

    LongTextDialog {
        id: removeDialog

        property var waypoint: GeoMapProvider.createWaypoint()

        title: qsTr("Remove from Device?")
        text: qsTr("Once the waypoint <strong>%1</strong> is removed, it cannot be restored.").arg(removeDialog.waypoint.name)

        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            WaypointLibrary.remove(removeDialog.waypoint)
            Global.toast.doToast(qsTr("Waypoint removed from device"))
        }
        onRejected: close()
    }

    LongTextDialog {
        id: removeSelectedDialog

        title: rowSelection.count === 1 ? qsTr("Remove Selected Waypoint?")
                                        : qsTr("Remove Selected Waypoints?")
        text: rowSelection.count === 1 ? qsTr("Once removed, the selected waypoint cannot be restored.")
                                       : qsTr("Once removed, the selected waypoints cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            // Take the count first: the selection loses removed waypoints
            const count = rowSelection.count
            WaypointLibrary.removeEntries(rowSelection.keys)
            Global.toast.doToast(count === 1 ? qsTr("Waypoint removed from device") : qsTr("Waypoints removed from device"))
            rowSelection.clear()
        }
    }

    LongTextDialog {
        id: clearDialog

        title: qsTr("Clear Waypoint Library?")
        standardButtons: Dialog.No | Dialog.Yes

        text: qsTr("Once cleared, the library cannot be restored.")

        onAccepted: {
            WaypointLibrary.clear()
            Global.toast.doToast(qsTr("Waypoint library cleared"))
        }
    }

    WaypointEditor {
        id: wpEditor

        onAccepted: {
            let newWP = waypoint.copy()
            newWP.name = newName
            newWP.notes = newNotes
            newWP.coordinate = QtPositioning.coordinate(newLatitude, newLongitude, newAltitudeMeter)
            WaypointLibrary.replace(waypoint, newWP)
            Global.toast.doToast(qsTr("Waypoint modified"))
        }

    }

    // The standard shortcut for "New" (Ctrl+N, ⌘N on macOS). The button is
    // invisible, and the shortcut disabled, while another page covers this one.
    Shortcut {
        enabled: addWPButton.visible
        sequences: [StandardKey.New]
        onActivated: addWPButton.click()
    }

    WaypointEditor {
        id: addWP

        title: qsTr("Add Waypoint")

        onAccepted: {
            let newWP = waypoint.copy()
            newWP.name = newName
            newWP.notes = newNotes
            newWP.coordinate = QtPositioning.coordinate(newLatitude, newLongitude, newAltitudeMeter)
            WaypointLibrary.add(newWP)
            Global.toast.doToast(qsTr("Waypoint added"))
        }

    }

    WaypointDescription {
        id: waypointDescription
    }

} // Page
