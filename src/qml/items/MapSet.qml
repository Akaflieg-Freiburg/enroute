/***************************************************************************
 *   Copyright (C) 2019-2023 by Stefan Kebekus                             *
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

Item {
    id: element

    width: parent ? parent.width : undefined
    height: gridLayout.height

    required property var model

    // Selection of the list, keyed by the object names of the map sets, see
    // ListSelection. Null where the list has no selection mode (first-run
    // dialog, Data tab).
    property ListSelection selection: null

    // True while the list is in selection mode
    readonly property bool selecting: element.selection !== null && element.selection.active

    GridLayout {
        id: gridLayout

        columnSpacing: 0
        rowSpacing: 0

        anchors.right: parent.right
        anchors.rightMargin: 0
        anchors.left: parent.left
        anchors.leftMargin: 0
        columns: 6

        SelectionCheckBox {
            selection: element.selection
            key: element.model.modelData.objectName
        }

        WordWrappingItemDelegate {
            id: mapDelegate

            text: element.model.modelData.objectName + `<br><font color="#606060" size="2">${element.model.modelData.infoText}</font>`
            icon.source: {
                if (element.model.modelData.updatable)
                    return "/icons/material/ic_new_releases.svg";
                if (element.model.modelData.contentType === Downloadable_Abstract.TerrainMap)
                    return "/icons/material/ic_terrain.svg";
                if (element.model.modelData.contentType === Downloadable_Abstract.Data)
                    return "/icons/material/ic_library_books.svg"
                return "/icons/material/ic_map.svg";
            }
            Layout.fillWidth: true

            // An installed map set has no action on tap and looks disabled.
            // With a selection mode it stays enabled, so that it takes the
            // long press that starts the selection mode.
            enabled: !element.model.modelData.hasFile || element.selection !== null
            dimmed: element.model.modelData.hasFile && !element.selecting

            onClicked: {
                if (element.selecting) {
                    PlatformAdaptor.vibrateBrief()
                    element.selection.toggle(element.model.modelData.objectName)
                    return
                }
                if (!element.model.modelData.downloading
                        && (!element.model.modelData.hasFile || element.model.modelData.updatable)) {
                    PlatformAdaptor.vibrateBrief()
                    element.model.modelData.startDownload()
                }
            }

            // As on the Flight Log page: the delegate's own signal, so that
            // no click follows on release. Ignore a cancelled press.
            onPressAndHold: {
                if ((element.selection === null) || !mapDelegate.pressed)
                    return
                PlatformAdaptor.vibrateBrief()
                element.selection.startWith(element.model.modelData.objectName)
            }
        }

        ToolButton {
            id: downloadButton
            icon.source: "/icons/material/ic_file_download.svg"
            visible: !element.selecting && (!element.model.modelData.hasFile && !element.model.modelData.downloading)
            onClicked: {
                PlatformAdaptor.vibrateBrief()
                element.model.modelData.startDownload()
            }
        }

        ToolButton {
            id: updateButton
            icon.source: "/icons/material/ic_refresh.svg"
            visible: !element.selecting && ((!element.model.modelData.updateSize.isNull()) && !element.model.modelData.downloading)
            onClicked: {
                PlatformAdaptor.vibrateBrief()
                element.model.modelData.update()
            }
        }

        ToolButton {
            id: cancelButton
            icon.source: "/icons/material/ic_cancel.svg"
            visible: !element.selecting && (element.model.modelData.downloading)
            onClicked: {
                PlatformAdaptor.vibrateBrief()
                element.model.modelData.stopDownload()
            }
        }

        MenuToolButton {
            id: mapSetMenuButton

            visible: !element.selecting && (element.model.modelData.hasFile & !element.model.modelData.downloading)

            menu: AutoSizingMenu {
                id: mapSetMenu

                Action {
                    id: infoAction

                    text: qsTr("Info")

                    onTriggered: {
                        PlatformAdaptor.vibrateBrief()
                        Global.dialogLoader.active = false
                        Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {title: element.model.modelData.objectName,
                                                   text: element.model.modelData.description,
                                                   standardButtons: Dialog.Ok})
                        Global.dialogLoader.active = true
                    }
                }
                Action {
                    id: renameAction

                    text: qsTr("Rename")
                    enabled: (element.model.modelData.contentType === Downloadable_Abstract.VAC)

                    onTriggered: {
                        PlatformAdaptor.vibrateBrief()
                        Global.dialogLoader.active = false
                        Global.dialogLoader.setSource("../dialogs/RenameVACDialog.qml", {oldName: element.model.modelData.objectName})
                        Global.dialogLoader.active = true
                    }
                }
                Action {
                    id: removeAction

                    text: qsTr("Uninstall")

                    onTriggered: {
                        PlatformAdaptor.vibrateBrief()
                        element.model.modelData.deleteFiles()
                    }
                }
            }

        } // ToolButton
    }

    Connections {
        target: element.model.modelData
        function onError(objectName, message) {
            // Show the error through Global.textDialogLoader, never through
            // Global.dialogLoader: this delegate can itself live inside
            // Global.dialogLoader (the first-run dialog lists map sets), and
            // deactivating that loader from within this handler destroys the
            // handler's own QML context while it is still running, which
            // crashes the app on the next line.
            Global.textDialogLoader.active = false
            Global.textDialogLoader.setSource("../dialogs/LongTextDialog.qml", {title: qsTr("Download Error"),
                                           text: qsTr("<p>Failed to download <strong>%1</strong>.</p><p>Reason: %2.</p>").arg(objectName).arg(message),
                                           standardButtons: Dialog.Ok})
            Global.textDialogLoader.active = true
        }
    }

}
