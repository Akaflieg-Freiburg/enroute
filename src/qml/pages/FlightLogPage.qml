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
import QtQuick.Dialogs
import QtQuick.Layouts

import akaflieg_freiburg.enroute

import "../dialogs"
import "../items"

Page {
    id: page
    title: qsTr("Flight Log")

    // Selection state
    property bool selectionMode: false
    property var selectedUuids: []

    // True if the export and remove actions have flights to operate on: the
    // selection in selection mode, the whole flight log otherwise.
    readonly property bool hasActionTarget: selectionMode ? selectedUuids.length > 0
                                                          : FlightLog.count > 0

    function toggleSelection(uuid) {
        var arr = page.selectedUuids.slice()
        var pos = arr.indexOf(uuid)
        if (pos >= 0) {
            arr.splice(pos, 1)
        } else {
            arr.push(uuid)
        }
        page.selectedUuids = arr
    }

    function exitSelectionMode() {
        page.selectionMode = false
        page.selectedUuids = []
    }

    // Flights cannot be edited while a flight is being recorded. This also
    // keeps the editor from overwriting a landing that is detected while it is
    // open: the editor writes back every field, also those that the user did
    // not touch. Test the state of the flight detector, which writes the
    // landing, and not Navigator.flightStatus, which can report "Ground" or
    // "Unknown" before the landing is written.
    readonly property bool canEditFlights: FlightLog.detectionState === FlightDetector.Idle

    // True while a flight is recorded and can be ended by hand
    readonly property bool inFlight: FlightLog.detectionState === FlightDetector.InFlight
                                     || FlightLog.detectionState === FlightDetector.LandingPhase

    function editFlight(flight) {
        PlatformAdaptor.vibrateBrief()
        flightEditor.editFlight = flight
        flightEditor.open()
    }

    // True from a header "Save as…" until its result arrives. On Android,
    // FileExchange.saveContent() returns at once and reports the result later
    // through saveContentResult(). ImportManager shows the toast or error.
    property bool savePending: false

    Connections {
        target: FileExchange

        function onSaveContentResult(result) {
            if (!page.savePending) {
                return
            }
            page.savePending = false
            if (result === "") {
                page.exitSelectionMode()
            }
        }
    }

    // Formats for shareData() and saveData(). Qt has no MIME type for IGC;
    // an IGC file is plain ASCII text.
    readonly property var exportFormats: ({
        "csv": { mimeType: "text/csv", suffix: "csv" },
        "json": { mimeType: "application/json", suffix: "json" },
        "igc": { mimeType: "text/plain", suffix: "igc" }
    })

    function showError(title, text) {
        errorDialog.title = title
        errorDialog.text = text
        errorDialog.open()
    }

    // Shares (Android, iOS) or exports (desktop) data in one of the
    // exportFormats, under the file name fileName. Shows "Aborted" or the
    // error dialog itself; emptyText if there is no data. Returns true on
    // success.
    function shareData(data, format, fileName, emptyText) {
        const title = Global.isAndroidOrIos ? qsTr("Error Sharing Data") : qsTr("Error Exporting Data")
        if (data.byteLength === 0) {
            page.showError(title, emptyText)
            return false
        }
        const errorString = FileExchange.shareContent(data, page.exportFormats[format].mimeType,
                                                      page.exportFormats[format].suffix, fileName)
        if (errorString === "abort") {
            Global.toast.doToast(qsTr("Aborted"))
            return false
        }
        if (errorString !== "") {
            page.showError(title, errorString)
            return false
        }
        return true
    }

    // Saves data (Android) in one of the exportFormats. The result arrives
    // later through saveContentResult(); ImportManager shows the toast or
    // error. With exitSelectionOnSuccess, the page leaves selection mode
    // once the save has succeeded, see savePending.
    function saveData(data, format, fileName, emptyText, exitSelectionOnSuccess) {
        if (data.byteLength === 0) {
            page.showError(qsTr("Error Saving Data"), emptyText)
            return
        }
        // Set before saveContent(): on some platforms the result arrives
        // during the call
        if (exitSelectionOnSuccess)
            page.savePending = true
        FileExchange.saveContent(data, page.exportFormats[format].mimeType,
                                 page.exportFormats[format].suffix, fileName)
    }

    // Shares (Android, iOS) or exports (desktop) the selected flights, or the
    // whole flight log outside selection mode, as "csv" (ForeFlight) or
    // "json" (Flight Log JSON). Leaves selection mode on success.
    function shareFlights(format) {
        const data = format === "csv" ? FlightLog.exportToForeFlight(page.selectedUuids)
                                      : FlightLog.exportToJSON(page.selectedUuids)
        if (page.shareData(data, format, qsTr("Flight Log"), qsTr("No data to export."))) {
            Global.toast.doToast(Global.isAndroidOrIos ? qsTr("Flight log shared") : qsTr("Flight log exported"))
            page.exitSelectionMode()
        }
    }

    // Saves (Android) the selected flights, or the whole flight log outside
    // selection mode, as "csv" or "json". Leaves selection mode once the save
    // has succeeded.
    function saveFlights(format) {
        const data = format === "csv" ? FlightLog.exportToForeFlight(page.selectedUuids)
                                      : FlightLog.exportToJSON(page.selectedUuids)
        page.saveData(data, format, qsTr("Flight Log"), qsTr("No data to export."), true)
    }

    // Called by main.qml for system Back (Android) and Escape (desktop) before
    // it pops the page. In selection mode, Back leaves selection mode, like the
    // X in the header. Returns true if the key was handled.
    function handleBack(): bool {
        if (page.selectionMode) {
            page.exitSelectionMode()
            return true
        }
        return false
    }

    // The selection follows the list: a flight that leaves the list is
    // deselected, so that the count in the header and the flights that the
    // export and remove actions operate on in selection mode are always ones on
    // screen. A flight leaves the list when the filter hides it, or when it is
    // removed from the flight log. Outside selection mode, export and clear
    // operate on the whole flight log, regardless of the filter.
    Connections {
        target: flightProxy

        function onRowsAboutToBeRemoved(parent, first, last) {
            if (page.selectedUuids.length === 0) {
                return
            }
            const leaving = []
            for (let row = first; row <= last; ++row) {
                leaving.push(flightProxy.data(flightProxy.index(row, 0), FlightLogModel.UuidRole))
            }
            page.selectedUuids = page.selectedUuids.filter((uuid) => leaving.indexOf(uuid) < 0)
        }

        function onModelAboutToBeReset() {
            page.selectedUuids = []
        }
    }

    header: PageHeader {

        height: 60 + SafeInsets.top
        leftPadding: SafeInsets.left
        rightPadding: SafeInsets.right
        topPadding: SafeInsets.top

        // Back arrow; in selection mode an X that ends the selection, as in
        // the selection bars of mail apps
        ToolButton {
            id: headerLeftButton

            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter

            display: AbstractButton.IconOnly
            text: page.selectionMode ? qsTr("End Selection") : qsTr("Back")
            icon.source: page.selectionMode ? "/icons/material/ic_clear.svg" : "/icons/material/ic_arrow_back.svg"
            ToolTip.visible: hovered
            ToolTip.text: text
            ToolTip.delay: Application.styleHints.mousePressAndHoldInterval

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                if (page.selectionMode) {
                    page.exitSelectionMode()
                } else {
                    Global.stackView.pop()
                }
            }
        }

        Label {
            id: headerTitle

            anchors.verticalCenter: parent.verticalCenter

            anchors.left: parent.left
            anchors.leftMargin: 72
            anchors.right: headerButtons.left

            text: page.selectionMode
                  ? (page.selectedUuids.length === 0
                     ? qsTr("Select flights")
                       //: Page header in selection mode. %1 is the number of
                       //: selected flights. Label form, so that the words do
                       //: not depend on the number.
                     : qsTr("Selected: %1").arg(page.selectedUuids.length))
                  : page.title
            elide: Label.ElideRight
            font.pixelSize: 20
            verticalAlignment: Qt.AlignVCenter
        }

        // In selection mode, the actions on the selection are icons in the
        // header and the ⋮ menu is hidden. Its other entries (settings,
        // import, hide track) do not depend on the selection.
        Row {
            id: headerButtons

            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter

            ToolButton {
                id: headerShareButton

                visible: page.selectionMode
                enabled: page.hasActionTarget

                display: AbstractButton.IconOnly
                text: Global.isAndroidOrIos ? qsTr("Share…") : qsTr("Export…")
                icon.source: Global.isAndroidOrIos ? "/icons/material/ic_share.svg" : "/icons/material/ic_file_upload.svg"
                ToolTip.visible: hovered
                ToolTip.text: text
                ToolTip.delay: Application.styleHints.mousePressAndHoldInterval

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    shareFormatMenu.open()
                }

                AutoSizingMenu {
                    id: shareFormatMenu

                    MenuItem {
                        text: qsTr("… to ForeFlight CSV file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.shareFlights("csv")
                        }
                    }

                    MenuItem {
                        text: qsTr("… to Flight Log JSON file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.shareFlights("json")
                        }
                    }
                }
            }

            ToolButton {
                id: headerSaveButton

                visible: page.selectionMode && Global.isAndroid
                enabled: page.hasActionTarget

                display: AbstractButton.IconOnly
                text: qsTr("Save…")
                icon.source: "/icons/material/ic_save.svg"

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    saveFormatMenu.open()
                }

                AutoSizingMenu {
                    id: saveFormatMenu

                    MenuItem {
                        text: qsTr("… to ForeFlight CSV file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.saveFlights("csv")
                        }
                    }

                    MenuItem {
                        text: qsTr("… to Flight Log JSON file")
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            page.saveFlights("json")
                        }
                    }
                }
            }

            ToolButton {
                id: headerRemoveButton

                visible: page.selectionMode
                enabled: page.hasActionTarget

                display: AbstractButton.IconOnly
                text: page.selectedUuids.length === 1 ? qsTr("Remove Selected Flight…")
                                                      : qsTr("Remove Selected Flights…")
                icon.source: "/icons/material/ic_delete.svg"
                ToolTip.visible: hovered
                ToolTip.text: text
                ToolTip.delay: Application.styleHints.mousePressAndHoldInterval

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    removeSelectedDialog.open()
                }
            }

            ToolButton {
                id: headerMenuToolButton

                visible: !page.selectionMode

                icon.source: "/icons/material/ic_more_vert.svg"
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    headerMenuX.open()
                }

                // Menu texts: actions in Title Case ("Clear Flight Log…"), the
                // checkable settings in sentence case ("Record GPS track"). An
                // ellipsis marks an action that opens a dialog, a file picker or
                // a submenu. Submenu entries continue the submenu title, as in
                // the route editor ("Share…" → "… to GPX file"). The menu is
                // only shown outside selection mode, so its actions operate on
                // the whole flight log.
                AutoSizingMenu {
                    id: headerMenuX
                    cascade: true

                    // The 'Save…' submenu applies to Android only. Submenu entries
                    // cannot be hidden declaratively, so remove it on other platforms.
                    Component.onCompleted: if (!Global.isAndroid) headerMenuX.removeMenu(headerSaveMenu)

                    MenuItem {
                        text: qsTr("Automatic flight detection")
                        checkable: true
                        checked: GlobalSettings.autoFlightDetection
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            GlobalSettings.autoFlightDetection = checked
                        }
                    }

                    MenuItem {
                        text: qsTr("Record GPS track")
                        checkable: true
                        enabled: GlobalSettings.autoFlightDetection
                        checked: GlobalSettings.autoFlightDetection && FlightLog.trackRecording
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            FlightLog.trackRecording = checked
                        }
                    }

                    MenuItem {
                        text: qsTr("Show live flight trace on map")
                        checkable: true
                        enabled: GlobalSettings.autoFlightDetection && FlightLog.trackRecording
                        checked: GlobalSettings.autoFlightDetection && FlightLog.trackRecording && FlightLog.showCurrentFlightTrace
                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            FlightLog.showCurrentFlightTrace = checked
                        }
                    }

                    MenuSeparator {}

                    // Formats in submenus, as in the route editor
                    AutoSizingMenu {
                        title: Global.isAndroidOrIos ? qsTr("Share…") : qsTr("Export…")
                        enabled: page.hasActionTarget

                        MenuItem {
                            text: qsTr("… to ForeFlight CSV file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                page.shareFlights("csv")
                            }
                        }

                        MenuItem {
                            text: qsTr("… to Flight Log JSON file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                page.shareFlights("json")
                            }
                        }
                    }

                    AutoSizingMenu {
                        id: headerSaveMenu

                        title: qsTr("Save…")
                        enabled: page.hasActionTarget

                        MenuItem {
                            text: qsTr("… to ForeFlight CSV file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                page.saveFlights("csv")
                            }
                        }

                        MenuItem {
                            text: qsTr("… to Flight Log JSON file")
                            onTriggered: {
                                headerMenuX.close()
                                PlatformAdaptor.vibrateBrief()
                                highlighted = false
                                page.saveFlights("json")
                            }
                        }
                    }

                    MenuItem {
                        text: qsTr("Import Flight Log JSON…")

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
                                importFlightLogDialog.open()
                            }
                        }

                        FileDialog {
                            id: importFlightLogDialog

                            acceptLabel: qsTr("Import")
                            rejectLabel: qsTr("Cancel")

                            fileMode: FileDialog.OpenFile

                            // This dialog is only ever opened on desktop (see onTriggered above),
                            // so a name filter is always safe to set here.
                            nameFilters: [qsTr("Flight Log JSON File (*.json)")]

                            onAccepted: {
                                PlatformAdaptor.vibrateBrief()
                                var countBefore = FlightLog.count
                                var errorString = FlightLog.importFromJSON(importFlightLogDialog.selectedFile)
                                if (errorString !== "") {
                                    page.showError(qsTr("Error Importing Data"), errorString)
                                    return
                                }
                                Global.toast.doToast(FlightLog.importedFlightsMessage(FlightLog.count - countBefore))
                            }
                            onRejected: {
                                PlatformAdaptor.vibrateBrief()
                            }
                        }
                    }

                    MenuItem {
                        text: qsTr("Hide Track from Map")
                        enabled: FlightLog.displayedTrackUuid !== ""

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            FlightLog.hideTrack()
                        }
                    }

                    MenuItem {
                        text: qsTr("Clear Flight Log…")
                        enabled: page.hasActionTarget

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            highlighted = false
                            clearDialog.open()
                        }
                    }
                }
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: SafeInsets.left
        anchors.rightMargin: SafeInsets.right
        anchors.bottomMargin: page.footer.visible ? 0 : SafeInsets.bottom

        // Detection status indicator
        Label {
            Layout.fillWidth: true
            Layout.leftMargin: font.pixelSize
            Layout.rightMargin: font.pixelSize
            Layout.topMargin: font.pixelSize / 4.0

            visible: FlightLog.detectionState !== FlightDetector.Idle
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap

            // One colour per state, from the Material palette. The shades
            // keep a contrast of at least 4.5:1 to the page background in
            // either theme. Orange is too light on white in every shade, so
            // the light theme uses Deep Orange.
            color: {
                const dark = Material.theme === Material.Dark
                switch (FlightLog.detectionState) {
                case FlightDetector.InFlight:
                    return Material.color(Material.Green, dark ? Material.Shade300 : Material.Shade800)
                case FlightDetector.LandingPhase:
                    return Material.color(Material.Blue, dark ? Material.Shade300 : Material.Shade800)
                default:
                    return dark ? Material.color(Material.Orange, Material.Shade300)
                                : Material.color(Material.DeepOrange, Material.Shade900)
                }
            }
            text: {
                switch (FlightLog.detectionState) {
                case FlightDetector.TakeoffPhase:
                    return "✈ " + qsTr("Takeoff detected — confirming altitude…")
                case FlightDetector.InFlight:
                    return "✈ " + (FlightLog.trackRecording
                        ? qsTr("In flight — recording…")
                        : qsTr("In flight"))
                case FlightDetector.LandingPhase:
                    return "✈ " + qsTr("Landing detected — confirming…")
                case FlightDetector.Idle:
                default:
                    return ""
                }
            }
        }

        FilterField {
            id: flightFilter

            listView: flightList

            Layout.fillWidth: true
            Layout.leftMargin: font.pixelSize/2.0
            Layout.rightMargin: font.pixelSize/2.0
        }

        DecoratedListView {
            id: flightList

            Layout.fillWidth: true
            Layout.fillHeight: true

            clip: true

            model: NameFilterProxyModel {
                id: flightProxy

                sourceModel: FlightLog.flightsModel
                filterRoleName: "searchKey"
                filterRoleIsSimplified: true
                filter: flightFilter.filter
            }

            delegate: flightDelegate
        }

        Label {
            Layout.fillWidth: true
            Layout.fillHeight: true

            visible: (flightList.count === 0)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            leftPadding: font.pixelSize * 2
            rightPadding: font.pixelSize * 2

            textFormat: Text.RichText
            wrapMode: Text.Wrap
            text: {
                if (flightFilter.filter !== "")
                    return qsTr("<h3>Sorry!</h3><p>No flights match your filter.</p>")
                if (GlobalSettings.autoFlightDetection)
                    return qsTr("<h3>No flights recorded</h3><p>Flights will be automatically recorded when takeoff and landing are detected near airfields. You can also add flights manually using the button below.</p>")
                return qsTr("<h3>No flights recorded</h3><p>Add flights using the button below.</p><p>The app can also record flights by itself, when it detects takeoff and landing near airfields. To use this, turn on \u201CAutomatic flight detection\u201D in the menu at the top right.</p>")
            }
        }
    }

    Component {
        id: flightDelegate

        RowLayout {
            id: flightRow

            required property flight flight

            width: flightList.width
            height: iDel.height

            // Return/Enter on the highlighted row triggers its primary action
            // (the trailing buttons stay mouse-only).
            signal clicked()
            onClicked: iDel.clicked()

            // Checkbox visible in selection mode
            CheckBox {
                visible: page.selectionMode
                checked: page.selectedUuids.indexOf(flightRow.flight.uuidString) >= 0
                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    page.toggleSelection(flightRow.flight.uuidString)
                }
            }

            SwipeToDeleteDelegate {
                id: iDel
                Layout.fillWidth: true

                // Horizontal margins must come from the delegate's padding, not
                // from anchors on the contentItem: a SwipeDelegate moves its
                // contentItem sideways while swiping, so it refuses to lay out a
                // contentItem that carries horizontal anchors.
                leftPadding: font.pixelSize
                rightPadding: font.pixelSize

                contentItem: ColumnLayout {
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4

                        Label {
                            Layout.fillWidth: true
                            text: {
                                var dep = flightRow.flight.departureICAO !== "" ? flightRow.flight.departureICAO : "?"
                                var arr = flightRow.flight.arrivalICAO !== "" ? flightRow.flight.arrivalICAO : "?"
                                return dep + "  \u2192  " + arr
                            }
                            font.bold: true
                            font.pixelSize: iDel.font.pixelSize * 1.1
                            elide: Text.ElideRight
                        }

                        // Tinted with the text colour of the theme, so it
                        // reads in night mode as well
                        Icon {
                            visible: flightRow.flight.hasTrack
                            source: "/icons/material/ic_timeline.svg"
                            Layout.preferredWidth: iDel.font.pixelSize * 1.1
                            Layout.preferredHeight: iDel.font.pixelSize * 1.1
                            opacity: 0.6
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: {
                            if (isNaN(flightRow.flight.startTime.getTime()))
                                return qsTr("No time data")
                            function pad2(n) { return n.toString().padStart(2, '0') }
                            var st = flightRow.flight.startTime
                            var dateStr = st.getUTCFullYear() + "-" + pad2(st.getUTCMonth()+1) + "-" + pad2(st.getUTCDate())
                            var startStr = pad2(st.getUTCHours()) + ":" + pad2(st.getUTCMinutes())
                            var lt = flightRow.flight.landingTime
                            var landStr = !isNaN(lt.getTime())
                                ? pad2(lt.getUTCHours()) + ":" + pad2(lt.getUTCMinutes()) : "--:--"
                            // Mark a landing on another UTC day than the
                            // takeoff with a superscript day count, as in
                            // "23:30 – 00:30⁺¹". An earlier day ("⁻¹") is
                            // possible through a JSON import. The flight
                            // editor shows the same count with the date,
                            // as in "+1 Sat 22 Nov".
                            if (landStr !== "--:--") {
                                const days = Math.round((Date.UTC(lt.getUTCFullYear(), lt.getUTCMonth(), lt.getUTCDate())
                                                       - Date.UTC(st.getUTCFullYear(), st.getUTCMonth(), st.getUTCDate()))
                                                      / (24 * 60 * 60 * 1000))
                                if (days !== 0) {
                                    const superscripts = "⁰¹²³⁴⁵⁶⁷⁸⁹"
                                    landStr += (days > 0 ? "⁺" : "⁻")
                                            + Math.abs(days).toString().split("").map(function(d) { return superscripts[Number(d)] }).join("")
                                }
                            }
                            return dateStr + "   " + startStr + " – " + landStr + " UTC"
                        }
                        font.pixelSize: iDel.font.pixelSize * 0.9
                        opacity: 0.7
                        elide: Text.ElideRight
                    }

                    Label {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: {
                            // Fields separated by " \u2022 ", as elsewhere in the
                            // app. The short fields that the app computes do not
                            // break: their spaces become no-break spaces
                            // (\u00A0), so they wrap only at the space after a
                            // "\u2022". Pilot name and comment are free text and
                            // keep their spaces, so a long text wraps between
                            // words. Line breaks in the free text (possible
                            // through a JSON import) become spaces.
                            const noBreak = function(p) { return p.replace(/ /g, "\u00A0") }
                            const freeText = function(p) { return p.replace(/\s+/g, " ").trim() }
                            var parts = []
                            if (flightRow.flight.aircraftCallsign !== "")
                                parts.push(noBreak(flightRow.flight.aircraftCallsign))
                            parts.push(...flightRow.flight.calculatedValues(Navigator.aircraft).map(noBreak))
                            if (flightRow.flight.landingCount > 1)
                                parts.push(noBreak(qsTr("Landings: %1").arg(flightRow.flight.landingCount)))
                            if (freeText(flightRow.flight.pilotName) !== "")
                                parts.push(freeText(flightRow.flight.pilotName))
                            if (freeText(flightRow.flight.comments) !== "")
                                parts.push(freeText(flightRow.flight.comments))
                            return parts.join("\u00A0\u2022 ")
                        }
                        wrapMode: Text.Wrap
                        // At most three lines; the comment comes last and is
                        // cut off with "…". The editor shows the full text.
                        maximumLineCount: 3
                        elide: Text.ElideRight
                        font.pixelSize: iDel.font.pixelSize * 0.85
                        opacity: 0.6
                    }
                }

                // Primary action: toggle the selection in selection mode, edit
                // the flight otherwise. While a flight is being recorded, the
                // flights cannot be edited and a tap does nothing.
                onClicked: {
                    if (page.selectionMode) {
                        PlatformAdaptor.vibrateBrief()
                        page.toggleSelection(flightRow.flight.uuidString)
                    } else if (page.canEditFlights) {
                        page.editFlight(flightRow.flight)
                    }
                }

                // Use the delegate's own signal, not a TapHandler: only a
                // connected pressAndHold makes the delegate suppress the click
                // that would otherwise follow on release and toggle the
                // selection back.
                onPressAndHold: {
                    // Ignore a press that was cancelled, for instance by the
                    // Android back gesture that starts on this row. Qt bug:
                    // QQuickSwipeDelegate::mouseUngrabEvent() only resets
                    // pressed, but does not stop the press-and-hold timer,
                    // so pressAndHold still follows (seen in Qt 6.12.1).
                    if (!iDel.pressed)
                        return
                    PlatformAdaptor.vibrateBrief()
                    page.selectionMode = true
                    page.toggleSelection(flightRow.flight.uuidString)
                }

                swipe.onCompleted: {
                    PlatformAdaptor.vibrateBrief()
                    removeDialog.flightUuid = flightRow.flight.uuidString
                    removeDialog.open()
                    // The row is removed from the model if the user confirms.
                    // Otherwise it stays, so return it to its normal position.
                    iDel.swipe.close()
                }
            }

            ToolButton {
                visible: !page.selectionMode && page.canEditFlights
                icon.source: "/icons/material/ic_mode_edit.svg"
                onClicked: page.editFlight(flightRow.flight)
            }

            MenuToolButton {
                visible: !page.selectionMode

                menu: AutoSizingMenu {
                    id: cptMenu

                    // Cascade, as the header menu. A submenu that replaces its
                    // menu does not take the Android Back key: Back would
                    // close the page instead of the submenu.
                    cascade: true

                    // The 'Save…' submenu applies to Android only. Submenu entries
                    // cannot be hidden declaratively, so remove it on other platforms.
                    Component.onCompleted: if (!Global.isAndroid) cptMenu.removeMenu(rowSaveMenu)

                    Action {
                        text: FlightLog.displayedTrackUuid === flightRow.flight.uuidString ? qsTr("Hide from Map") : qsTr("Show on Map")
                        enabled: flightRow.flight.hasTrack

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            if (FlightLog.displayedTrackUuid === flightRow.flight.uuidString) {
                                FlightLog.hideTrack()
                            } else if (!FlightLog.showTrack(flightRow.flight.uuidString)) {
                                Global.toast.doToast(qsTr("Track data could not be read."))
                            }
                        }
                    }

                    AutoSizingMenu {
                        title: Global.isAndroidOrIos ? qsTr("Share…") : qsTr("Export…")

                        MenuItem {
                            text: qsTr("… to ForeFlight CSV file")
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                if (page.shareData(FlightLog.exportToForeFlight([flightRow.flight.uuidString]), "csv",
                                                   flightRow.flight.suggestedFilename(), qsTr("No data to export."))) {
                                    Global.toast.doToast(Global.isAndroidOrIos ? qsTr("Flight shared") : qsTr("Flight exported"))
                                }
                            }
                        }

                        MenuItem {
                            text: qsTr("… to Flight Log JSON file")
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                if (page.shareData(FlightLog.exportToJSON([flightRow.flight.uuidString]), "json",
                                                   flightRow.flight.suggestedFilename(), qsTr("No data to export."))) {
                                    Global.toast.doToast(Global.isAndroidOrIos ? qsTr("Flight shared") : qsTr("Flight exported"))
                                }
                            }
                        }

                        MenuItem {
                            text: qsTr("… to IGC file")
                            enabled: flightRow.flight.hasTrack
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                if (page.shareData(FlightLog.exportToIGC(flightRow.flight.uuidString), "igc",
                                                   flightRow.flight.suggestedFilename(), qsTr("Track data could not be read."))) {
                                    Global.toast.doToast(Global.isAndroidOrIos ? qsTr("Track shared") : qsTr("Track exported"))
                                }
                            }
                        }
                    }

                    AutoSizingMenu {
                        id: rowSaveMenu

                        title: qsTr("Save…")

                        MenuItem {
                            text: qsTr("… to ForeFlight CSV file")
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                page.saveData(FlightLog.exportToForeFlight([flightRow.flight.uuidString]), "csv",
                                              flightRow.flight.suggestedFilename(), qsTr("No data to export."), false)
                            }
                        }

                        MenuItem {
                            text: qsTr("… to Flight Log JSON file")
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                page.saveData(FlightLog.exportToJSON([flightRow.flight.uuidString]), "json",
                                              flightRow.flight.suggestedFilename(), qsTr("No data to export."), false)
                            }
                        }

                        MenuItem {
                            text: qsTr("… to IGC file")
                            enabled: flightRow.flight.hasTrack
                            onTriggered: {
                                cptMenu.close()
                                PlatformAdaptor.vibrateBrief()
                                page.saveData(FlightLog.exportToIGC(flightRow.flight.uuidString), "igc",
                                              flightRow.flight.suggestedFilename(), qsTr("Track data could not be read."), false)
                            }
                        }
                    }

                    Action {
                        text: qsTr("Delete IGC Track…")
                        enabled: flightRow.flight.hasTrack

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            removeTrackDialog.flightUuid = flightRow.flight.uuidString
                            removeTrackDialog.open()
                        }
                    }

                    Action {
                        text: qsTr("Remove…")

                        onTriggered: {
                            PlatformAdaptor.vibrateBrief()
                            removeDialog.flightUuid = flightRow.flight.uuidString
                            removeDialog.open()
                        }
                    }
                }
            }
        }
    }

    // In selection mode, "Add Flight" is hidden: the header shows the actions
    // on the selection. "End Flight" stays. Without a button, the footer is
    // hidden as a whole, and the list takes the bottom safe-area inset.
    footer: Footer {
        // Not addFlightButton.visible: a child of a hidden item reads as
        // invisible, so the footer would never show again
        visible: !page.selectionMode || page.inFlight

        ColumnLayout {
            width: parent.width

            // "End Flight" sits here, next to "Add Flight", and not above the
            // list: there it left no room for the list on landscape phones.
            // On narrow screens both buttons shrink and elide their text. The
            // spacers center the buttons; they take the space left over once
            // the buttons have their full width. The layout rounds sizes down
            // to whole pixels, so round the maximum up: with a fractional
            // implicitWidth as maximum, the text was elided by a fraction of
            // a pixel.
            RowLayout {
                Item { Layout.fillWidth: true }

                Button {
                    id: addFlightButton

                    visible: !page.selectionMode
                    flat: true
                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)
                    text: qsTr("Add Flight")
                    icon.source: "/icons/material/ic_add_circle.svg"

                    onClicked: {
                        PlatformAdaptor.vibrateBrief()

                        // Prefill aircraft callsign from current aircraft
                        var acName = Navigator.aircraft.name

                        // Prefill arrival with the airfield where the device is
                        // on the ground now: the flight is probably logged right
                        // after landing there. currentAirfield() is invalid in
                        // flight, also while automatic flight detection is off.
                        var nearestAD = ""
                        const wp = FlightLog.currentAirfield()
                        if (wp.isValid)
                            nearestAD = wp.shortName

                        // Prefill departure with last arrival of this aircraft.
                        // Without one, assume a local flight from the airfield
                        // where the device is now.
                        var departure = FlightLog.lastArrivalICAO(acName)
                        if (departure === "")
                            departure = nearestAD

                        addFlightEditor.editFlight = FlightLog.createFlight(departure, nearestAD, "", "", "", "", "", "", acName, "")
                        addFlightEditor.open()
                    }
                }

                // Manual "End Flight" button, visible when in flight and
                // auto-detection cannot detect the landing (e.g. no nearby
                // ICAO airport, GPS issues).
                Button {
                    id: endFlightButton

                    Layout.fillWidth: true
                    Layout.maximumWidth: Math.ceil(implicitWidth)

                    visible: page.inFlight
                    text: qsTr("End Flight")
                    icon.source: "/icons/material/ic_flight_land.svg"
                    highlighted: true

                    onClicked: {
                        PlatformAdaptor.vibrateBrief()
                        endFlightDialog.open()
                    }
                }

                Item { Layout.fillWidth: true }
            }
        }
    }


    //
    // Dialogs
    //

    // Error of an export, share, save or import; see showError()
    LongTextDialog {
        id: errorDialog

        standardButtons: Dialog.Ok
    }

    LongTextDialog {
        id: removeTrackDialog

        property string flightUuid: ""

        title: qsTr("Delete Track?")
        text: qsTr("Once deleted, the recorded track data cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            if (FlightLog.removeTrack(removeTrackDialog.flightUuid)) {
                Global.toast.doToast(qsTr("Track deleted"))
            }
        }
    }

    LongTextDialog {
        id: removeDialog

        property string flightUuid: ""

        title: qsTr("Remove Flight?")
        text: qsTr("Once removed, this flight record cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            if (FlightLog.removeFlight(removeDialog.flightUuid)) {
                Global.toast.doToast(qsTr("Flight removed"))
            }
        }
    }

    LongTextDialog {
        id: clearDialog

        title: qsTr("Clear Flight Log?")
        text: qsTr("Once cleared, the flight log cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            if (FlightLog.clearFlights()) {
                Global.toast.doToast(qsTr("Flight log cleared"))
            }
        }
    }

    LongTextDialog {
        id: removeSelectedDialog

        title: page.selectedUuids.length === 1 ? qsTr("Remove Selected Flight?")
                                               : qsTr("Remove Selected Flights?")
        text: page.selectedUuids.length === 1 ? qsTr("Once removed, the selected flight record cannot be restored.")
                                              : qsTr("Once removed, the selected flight records cannot be restored.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            // Take the count first: the selection loses removed flights
            const count = page.selectedUuids.length
            // On failure, keep the selection, so that the user can try again
            if (FlightLog.removeFlights(page.selectedUuids)) {
                Global.toast.doToast(count === 1 ? qsTr("Flight removed") : qsTr("Flights removed"))
                page.exitSelectionMode()
            }
        }
    }

    LongTextDialog {
        id: endFlightDialog

        title: qsTr("End Flight?")
        text: qsTr("This will set the landing time to the current UTC time. You can edit the flight entry afterwards to correct the details.")
        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            FlightLog.endFlight()
        }
    }

    FlightLogEntryEditor {
        id: flightEditor

        title: qsTr("Edit Flight")

        onApplied: {
            const edited = flightEditor.resultFlight()
            if (FlightLog.updateFlight(edited.uuidString, edited)) {
                flightEditor.accept()
                Global.toast.doToast(qsTr("Flight updated"))
            }
        }
    }

    FlightLogEntryEditor {
        id: addFlightEditor

        title: qsTr("Add Flight")

        onApplied: {
            if (FlightLog.addFlight(addFlightEditor.resultFlight())) {
                addFlightEditor.accept()
                Global.toast.doToast(qsTr("Flight added"))
            }
        }
    }

} // Page
