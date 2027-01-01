/***************************************************************************
 *   Copyright (C) 2019-2026 by Stefan Kebekus                             *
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

Page {
    id: pg
    objectName: "DataManagerPage"

    title: qsTr("Map and Data Library")

    // Focus the SwipeView when the page becomes current (see main.qml). Its rows
    // have no single primary action, so this enables keyboard navigation (arrows/
    // Home/End/PageUp/PageDown) of the visible tab's list only — Return does
    // nothing here. Focus follows the tab via the per-list bindings below.
    property Item defaultFocusItem: sv

    Component {
        id: sectionHeading

        Control {
            required property string section

            height: lbl.height

            Label {
                id: lbl

                x: font.pixelSize
                text: parent.section
                font.pixelSize: parent.font.pixelSize*1.2
                font.bold: true
            }
        }
    }

    Component {
        id: vacDelegate
        Item {
            id: element

            width: parent ? parent.width : undefined
            height: gridLayout.height

            required property vac vac

            // Only manually imported charts can be uninstalled one by one;
            // the others belong to a downloaded collection
            readonly property bool removable: element.vac.collection === ""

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
                    selection: vacSelection
                    key: element.vac.name
                    enabled: element.removable
                }

                WordWrappingItemDelegate {
                    id: vacItem

                    text: element.vac.name + `<br><font color="#606060" size="2">${element.vac.infoText}</font>`
                    icon.source: "/icons/material/ic_map.svg"
                    Layout.fillWidth: true

                    onClicked: {
                        if (vacSelection.active && element.removable) {
                            PlatformAdaptor.vibrateBrief()
                            vacSelection.toggle(element.vac.name)
                        }
                    }

                    // As on the Flight Log page: the delegate's own signal,
                    // so that no click follows on release. Ignore a
                    // cancelled press. Charts of a collection cannot be
                    // selected.
                    onPressAndHold: {
                        if (!vacItem.pressed || !element.removable)
                            return
                        PlatformAdaptor.vibrateBrief()
                        vacSelection.startWith(element.vac.name)
                    }
                }

                MenuToolButton {
                    id: mapSetMenuButton

                    visible: !vacSelection.active

                    menu: AutoSizingMenu {
                        id: mapSetMenu

                        Action {
                            id: infoAction

                            text: qsTr("Info")

                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                Global.dialogLoader.active = false
                                Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {title: element.vac.name,
                                                                  text: element.vac.description,
                                                                  standardButtons: Dialog.Ok})
                                Global.dialogLoader.active = true
                            }
                        }
                        Action {
                            id: renameAction

                            text: qsTr("Rename")
                            enabled: element.vac.collection === ""

                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                Global.dialogLoader.active = false
                                Global.dialogLoader.setSource("../dialogs/RenameVACDialog.qml", {oldName: element.vac.name})
                                Global.dialogLoader.active = true
                            }
                        }
                        Action {
                            id: removeAction

                            text: qsTr("Uninstall")
                            enabled: element.vac.collection === ""

                            onTriggered: {
                                PlatformAdaptor.vibrateBrief()
                                VACLibrary.remove(element.vac.name)
                            }
                        }
                    }

                } // ToolButton
            }
        }
    }

    // Selection modes of the Maps and the VAC tab, see ListSelection. The
    // map sets are keyed by object name, the charts by name. Switching the
    // tab ends the selection mode.
    ListSelection {
        id: mapSelection
    }

    ListSelection {
        id: vacSelection

        model: vacProxy
        keyRole: VACLibrary.NameRole
    }

    // Selection of the current tab. The Data tab has none.
    readonly property ListSelection currentSelection: sv.currentIndex === 1 ? vacSelection : mapSelection

    // Called by main.qml for Back and Escape before it pops the page
    function handleBack(): bool {
        return mapSelection.handleBack() || vacSelection.handleBack()
    }

    // The selected map sets
    function selectedMapSets() {
        return Array.from(DataManager.mapSets.downloadables) // qmllint disable unresolved-type
            .filter((mapSet) => mapSelection.contains(mapSet.objectName))
    }

    // True if the map set can be downloaded or updated now
    function canDownload(mapSet): bool {
        return !mapSet.downloading && (!mapSet.hasFile || !mapSet.updateSize.isNull())
    }

    // True if the map set can be uninstalled now
    function canUninstall(mapSet): bool {
        return mapSet.hasFile && !mapSet.downloading
    }

    header: SelectionHeader {
        selection: pg.currentSelection
        // The Data tab has no selection mode, and charts of a collection
        // cannot be selected. Without a map list and during its download, a
        // message covers the lists.
        selectable: {
            if (DataManager.appUpdateRequired || DataManager.mapList.downloading || !DataManager.mapList.hasFile)
                return false
            switch (sv.currentIndex) {
            case 0:
                return mapsList.count > 0
            case 1:
                return VACLibrary.hasManuallyImported && (vacList.count > 0)
            default:
                return false
            }
        }
        title: pg.title
        emptySelectionTitle: sv.currentIndex === 1 ? qsTr("Select approach charts") : qsTr("Select maps")

        normalActions: [
            ToolButton {
                id: headerMenuToolButton

                icon.source: "/icons/material/ic_more_vert.svg"
                icon.color: "white"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    headerMenuX.open()
                }

                AutoSizingMenu {
                    id: headerMenuX

                    MenuItem {
                        id: updateMenu

                        text: qsTr("Update list of maps and data")

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            DataManager.mapList.startDownload()
                        }
                    }

                    MenuItem {
                        id: downloadUpdatesMenu

                        text: qsTr("Download all updates…")
                        enabled: (!DataManager.items.updateSize.isNull())

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            DataManager.items.update()
                        }
                    }

                    MenuSeparator { }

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
                            nameFilters: Qt.platform.os === "android" ? undefined : [qsTr("OpenAir Airspace Data (*.txt)"),
                                                                                     qsTr("CUB Airspace Data (*.cub)"),
                                                                                     qsTr("Raster and Vector Maps (*.mbtiles)"),
                                                                                     qsTr("Trip Kits (*.zip)"),
                                                                                     qsTr("Visual Approach Charts (*.tif *.tiff)")]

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

                    MenuSeparator { }

                    MenuItem {
                        text: qsTr("Clear VAC library…")
                        enabled: VACLibrary.hasManuallyImported

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            clearVACDialog.open()
                        }

                    }

                }
            }
        ]

        selectionActions: [
            SelectionActionButton {
                selection: mapSelection
                visible: sv.currentIndex === 0
                enabled: pg.selectedMapSets().some((mapSet) => pg.canDownload(mapSet))
                text: qsTr("Download or Update Selected Maps")
                icon.source: "/icons/material/ic_file_download.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    for (const mapSet of pg.selectedMapSets()) {
                        if (!pg.canDownload(mapSet))
                            continue
                        if (mapSet.hasFile)
                            mapSet.update()
                        else
                            mapSet.startDownload()
                    }
                    // The rows show the progress
                    mapSelection.clear()
                }
            },

            SelectionActionButton {
                selection: mapSelection
                visible: sv.currentIndex === 0
                enabled: pg.selectedMapSets().some((mapSet) => pg.canUninstall(mapSet))
                text: qsTr("Uninstall Selected Maps…")
                icon.source: "/icons/material/ic_delete.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    uninstallMapsDialog.open()
                }
            },

            SelectionActionButton {
                selection: vacSelection
                visible: sv.currentIndex === 1
                text: qsTr("Uninstall Selected Approach Charts…")
                icon.source: "/icons/material/ic_delete.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    uninstallVACsDialog.open()
                }
            }
        ]
    }


    TabBar {
        id: bar

        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        leftPadding: SafeInsets.left
        rightPadding: SafeInsets.right

        currentIndex: sv.currentIndex
        TabButton {
            text: qsTr("Maps")
            onClicked: PlatformAdaptor.vibrateBrief()
        }
        TabButton {
            text: "VAC"
            onClicked: PlatformAdaptor.vibrateBrief()
        }
        TabButton {
            text: qsTr("Data")
            onClicked: PlatformAdaptor.vibrateBrief()
        }
    }


    SwipeView{
        id: sv

        // SwipeView is a focus scope; it must hold focus for keys to reach the
        // current tab's list (see the per-list focus bindings).
        focus: true

        currentIndex: bar.currentIndex
        onCurrentIndexChanged: {
            mapSelection.clear()
            vacSelection.clear()
        }
        anchors.top: bar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom

        anchors.bottomMargin: pg.footer.visible ? 0 : SafeInsets.bottom
        anchors.leftMargin: SafeInsets.left
        anchors.rightMargin: SafeInsets.right

        clip: true

        ColumnLayout {
            id: mapsTab

            FilterField {
                id: mapsFilter

                findShortcutEnabled: mapsTab.SwipeView.isCurrentItem

                Layout.fillWidth: true
                Layout.leftMargin: font.pixelSize/2.0
                Layout.rightMargin: font.pixelSize/2.0
            }

            DecoratedListView {
                id: mapsList

                Layout.fillHeight: true
                Layout.fillWidth: true
                clip: true
                // The list, not the filter field, owns focus here: this page is
                // primarily browsed, and the keyboard navigation of
                // DecoratedListView must keep working. The field is reached by
                // tap or by Tab.
                focus: mapsTab.SwipeView.isCurrentItem
                model: Array.from(DataManager.mapSets.downloadables) // qmllint disable unresolved-type
                            .filter((mapSet) => Librarian.matches(mapSet.objectName, mapsFilter.filter))
                delegate: MapSet {
                    selection: mapSelection
                }

                // The selection follows the list, see ListSelection
                onModelChanged: mapSelection.retainOnly(Array.from(mapsList.model).map((mapSet) => mapSet.objectName))

                section.property: "section"
                section.delegate: sectionHeading

                // Refresh list of maps on overscroll
                property int refreshFlick: 0
                onFlickStarted: {
                    refreshFlick = atYBeginning
                }
                onFlickEnded: {
                    if ( atYBeginning && refreshFlick ) {
                        PlatformAdaptor.vibrateBrief()
                        DataManager.mapList.startDownload()
                    }
                }

                Label {
                    anchors.fill: parent
                    anchors.topMargin: font.pixelSize*2

                    // Only shown for an active filter. The empty-library cases
                    // are covered by the page-wide labels further below.
                    visible: (mapsList.count === 0) && (mapsFilter.filter !== "")

                    horizontalAlignment: Text.AlignHCenter
                    leftPadding: font.pixelSize*2
                    rightPadding: font.pixelSize*2
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap

                    text: qsTr("<h3>Sorry!</h3><p>No maps match your filter.</p>")
                }
            }
        }

        ColumnLayout {
            id: vacTab

            FilterField {
                id: vacFilter

                findShortcutEnabled: vacTab.SwipeView.isCurrentItem

                Layout.fillWidth: true
                Layout.leftMargin: font.pixelSize/2.0
                Layout.rightMargin: font.pixelSize/2.0
            }

            DecoratedListView {
                id: vacList

                Layout.fillHeight: true
                Layout.fillWidth: true
                clip: true
                focus: vacTab.SwipeView.isCurrentItem
                model: NameFilterProxyModel {
                    id: vacProxy

                    sourceModel: VACLibrary
                    filter: vacFilter.filter
                }

                delegate: vacDelegate

                section.property: "section"
                section.delegate: sectionHeading

                // Refresh list of maps on overscroll
                property int refreshFlick: 0
                onFlickStarted: {
                    refreshFlick = atYBeginning
                }
                onFlickEnded: {
                    if ( atYBeginning && refreshFlick ) {
                        PlatformAdaptor.vibrateBrief()
                        DataManager.mapList.startDownload()
                    }
                }

                Label {
                    anchors.fill: parent
                    anchors.bottomMargin: font.pixelSize
                    anchors.leftMargin: font.pixelSize
                    anchors.rightMargin: font.pixelSize
                    anchors.topMargin: font.pixelSize

                    background: Rectangle {color: Global.pageBackgroundColor}
                    visible: VACLibrary.isEmpty || (vacList.count === 0)

                    horizontalAlignment: Text.AlignHCenter
                    verticalAlignment : Text.AlignVCenter
                    textFormat: Text.RichText
                    wrapMode: Text.Wrap

                    text: VACLibrary.isEmpty
                          ? Global.withLinkColor("<p>" + qsTr("There are no approach charts installed. The <a href='x'>manual</a> explains how to install and use them.") + "</p>")
                          : qsTr("<h3>Sorry!</h3><p>No approach charts match your filter.</p>")
                    onLinkActivated: {
                        PlatformAdaptor.vibrateBrief()
                        Global.openManual("forward.html#vac-tutorial")
                    }

                }
            }
        }

        DecoratedListView {
            Layout.fillHeight: true
            Layout.fillWidth: true
            clip: true
            focus: SwipeView.isCurrentItem
            model: DataManager.databases.downloadables // qmllint disable unresolved-type
            delegate: MapSet {}

            section.property: "section"
            section.delegate: sectionHeading

            // Refresh list of maps on overscroll
            property int refreshFlick: 0
            onFlickStarted: {
                refreshFlick = atYBeginning
            }
            onFlickEnded: {
                if ( atYBeginning && refreshFlick ) {
                    PlatformAdaptor.vibrateBrief()
                    DataManager.mapList.startDownload()
                }
            }
        }
    }


    Label {
        id: appUpdateRequiredWarning

        anchors.fill: parent

        leftPadding: font.pixelSize*2
        rightPadding: font.pixelSize*2

        background: Rectangle {color: Global.pageBackgroundColor}
        visible: DataManager.appUpdateRequired

        horizontalAlignment: Text.AlignHCenter
        verticalAlignment : Text.AlignVCenter
        textFormat: Text.RichText
        wrapMode: Text.Wrap

        text: qsTr("<h3>Update required!</h3>")
              + Librarian.getStringFromRessource("appUpdateRequired")
    }

    Label {
        id: noMapListWarning

        anchors.fill: parent
        anchors.bottomMargin: font.pixelSize
        anchors.leftMargin: font.pixelSize
        anchors.rightMargin: font.pixelSize
        anchors.topMargin: font.pixelSize

        background: Rectangle {color: Global.pageBackgroundColor}
        visible: !DataManager.mapList.downloading && !DataManager.mapList.hasFile

        horizontalAlignment: Text.AlignHCenter
        verticalAlignment : Text.AlignVCenter
        textFormat: Text.RichText
        wrapMode: Text.Wrap

        text: qsTr("<h3>Sorry!</h3><p>The list of available maps has not yet been downloaded from the server. You can restart the download manually using button below.</p>")
    }

    Rectangle {
        id: downloadIndicator

        anchors.fill: parent

        color: Global.pageBackgroundColor
        visible: DataManager.mapList.downloading

        ColumnLayout {
            anchors.fill: parent

            Item {
                Layout.fillHeight: true
            }

            Label {
                id: downloadIndicatorLabel

                Layout.fillWidth: true

                horizontalAlignment: Text.AlignHCenter
                verticalAlignment : Text.AlignVCenter
                textFormat: Text.RichText
                wrapMode: Text.Wrap

                leftPadding: font.pixelSize*2
                rightPadding: font.pixelSize*2

                text: qsTr("<h3>Download in progress…</h3><p>Please stand by while we download the list of available maps from the server…</p>")
            }

            BusyIndicator {
                Layout.fillWidth: true
            }

            Item {
                Layout.fillHeight: true
            }

        }

        // The Connections and the SequentialAnimation here provide a fade-out animation for the downloadindicator.
        // Without this, the downaloadIndication would not be visible on very quick downloads, leaving the user
        // without any feedback if the download did actually take place.
        Connections {
            target: DataManager.mapList
            function onDownloadingChanged () {
                if (DataManager.mapList.downloading) {
                    downloadIndicator.visible = true
                    downloadIndicator.opacity = 1.0
                } else
                    fadeOut.start()
            }
        }
        SequentialAnimation{
            id: fadeOut
            NumberAnimation { target: downloadIndicator; property: "opacity"; to:1.0; duration: 400 }
            NumberAnimation { target: downloadIndicator; property: "opacity"; to:0.0; duration: 400 }
            NumberAnimation { target: downloadIndicator; property: "visible"; to:1.0; duration: 20}
        }
    }


    footer: Footer {
        width: parent.width

        // Hidden in selection mode, as on the Flight Log page
        visible: !mapSelection.active && !vacSelection.active
                 && ((!DataManager.mapList.downloading && !DataManager.mapList.hasFile) || ((!DataManager.items.downloading) && !DataManager.mapsAndData.updateSize.isNull()))
        contentHeight: Math.max(downloadMapListActionButton.height, downloadUpdatesActionButton.height)
        bottomPadding: SafeInsets.bottom

        ToolButton {
            id: downloadMapListActionButton
            anchors.centerIn: parent
            visible: !DataManager.mapList.downloading && !DataManager.mapList.hasFile

            text: qsTr("Download list of maps…")
            icon.source: "/icons/material/ic_file_download.svg"

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                DataManager.updateRemoteDataItemListIfOutdated()
            }
        }

        ToolButton {
            id: downloadUpdatesActionButton
            anchors.centerIn: parent
            visible: !DataManager.items.downloading && !DataManager.mapsAndData.updateSize.isNull()

            text: qsTr("Update")
            icon.source: "/icons/material/ic_file_download.svg"

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                DataManager.mapsAndData.update()
            }
        }
    }

    // Show error when list of maps cannot be downloaded
    Connections {
        target: DataManager
        function onError (message) {
            Global.textDialogLoader.active = false
            Global.textDialogLoader.title = qsTr("Download Error")
            Global.textDialogLoader.text = qsTr("<p>Failed to download the list of aviation maps.</p><p>Reason: %1.</p>").arg(message)
            Global.textDialogLoader.source = "dialogs/ErrorDialog.qml"
            Global.textDialogLoader.active = true
        }
    }

    LongTextDialog {
        id: uninstallMapsDialog

        title: qsTr("Uninstall Selected Maps?")
        text: qsTr("The selected maps will be removed from this device. You can download them again later.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            for (const mapSet of pg.selectedMapSets()) {
                if (pg.canUninstall(mapSet))
                    mapSet.deleteFiles()
            }
            Global.toast.doToast(qsTr("Maps uninstalled"))
            mapSelection.clear()
        }
    }

    LongTextDialog {
        id: uninstallVACsDialog

        title: qsTr("Uninstall Selected Approach Charts?")
        text: qsTr("Once uninstalled, the selected approach charts cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            // Copy the keys first: the selection loses removed charts
            const names = Array.from(vacSelection.keys)
            for (const name of names)
                VACLibrary.remove(name)
            Global.toast.doToast(qsTr("Approach charts uninstalled"))
            vacSelection.clear()
        }
    }

    LongTextDialog {
        id: clearVACDialog

        title: qsTr("Clear approach chart Library?")
        standardButtons: Dialog.No | Dialog.Yes

        text: qsTr("Once cleared, the approach charts cannot be restored.") + " "
              + qsTr("Charts from downloaded collections are not affected; remove them by deleting the corresponding maps.")

        onAccepted: {
            VACLibrary.clear()
            Global.toast.doToast(qsTr("Approach chart library cleared"))
        }
    }

} // Page

