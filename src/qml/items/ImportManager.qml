/***************************************************************************
 *   Copyright (C) 2020-2025 by Stefan Kebekus                             *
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

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../dialogs"
import "../items"
import "../pages"

Item {
    id: importManager

    property string filePath: ""
    property int fileFunction: FileExchange.UnknownFunction


    Component.onCompleted: {
        FileExchange.onGUISetupCompleted()
    }

    // Import the file under the given name. Ask first if that would replace a map
    // that was imported earlier. The argument 'nameDialog' is the dialog where the
    // user entered the name.
    function importMap(nameDialog: Dialog, name: string, contentType: int) {
        overwriteMapDialog.nameDialog = nameDialog
        overwriteMapDialog.name = name
        overwriteMapDialog.contentType = contentType
        if (DataManager.importExists(name, contentType))
            overwriteMapDialog.open()
        else
            overwriteMapDialog.doImport()
    }

    Connections {
        // False positive of the QML linter: FileExchange derives from QObject, but in
        // full-module runs the check fails because this file is seen both as a module
        // type and through relative 'import "../items"' directory imports.
        target: FileExchange // qmllint disable incompatible-type

        function onImportError(text) {
            errLbl.text = text
            errorDialog.open()
        }

        function onSaveContentResult(result) {
            if (result === "") {
                Global.toast.doToast(qsTr("File saved"))
                return
            }
            if (result === "abort") {
                Global.toast.doToast(qsTr("Aborted"))
                return
            }
            Global.dialogLoader.active = false
            Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {
                                              title: qsTr("Error Saving Data…"),
                                              text: result,
                                              standardButtons: Dialog.Ok})
            Global.dialogLoader.active = true
        }

        function onOpenFileRequest(fileName, info, fileFunction) {
            Global.appWindow.raise()
            Global.appWindow.requestActivate()

            importManager.filePath = fileName
            importManager.fileFunction = fileFunction
            if (fileName === "")
                return

            if (fileFunction === FileExchange.WaypointLibrary) {
                importWPLibraryDialog.open()
                return
            }
            if (fileFunction === FileExchange.FlightRouteOrWaypointLibrary) {
                chooseFRorWPDialog.open()
                return
            }
            if (fileFunction === FileExchange.VectorMap) {
                mapNameVector.text = ""
                importVectorMapDialog.open()
                return
            }
            if (fileFunction === FileExchange.RasterMap) {
                mapNameRaster.text = ""
                importRasterMapDialog.open()
                return
            }
            if (fileFunction === FileExchange.FlightRoute) {
                if (Navigator.flightRoute.size > 0)
                    importFlightRouteDialog.open()
                else
                    importFlightRouteDialog.importRoute()
                return
            }
            if (fileFunction === FileExchange.Image) {
                errLbl.text = qsTr("The file <strong>%1</strong> seems to contain an image without georeferencing information.").arg(fileName)
                errorDialog.open()
                return
            }
            if (fileFunction === FileExchange.TripKit) {
                importTripKitDialog.open()
                return
            }
            if (fileFunction === FileExchange.OpenAir || fileFunction === FileExchange.Cub) {
                openAirInfoLabel.text = info;
                mapNameOpenAir.text = ""
                importOpenAirDialog.open()
                return
            }
            if (fileFunction === FileExchange.ZipFile) {
                errLbl.text = qsTr("The file <strong>%1</strong> seems to contain a zip file without the data required in a tripkit.").arg(fileName)
                errorDialog.open()
                return
            }
            if (fileFunction === FileExchange.FlightLogJSON) {
                importFlightLogJSONDialog.open()
                return
            }

            errLbl.text = qsTr("The file type of the file <strong>%1</strong> cannot be recognized.").arg(fileName)
            errorDialog.open()
            return
        }

        function onImportRouteToLibraryRequest(fileName, unmingledFilename) {
            const errorString = Librarian.import(Librarian.Routes, fileName, unmingledFilename)
            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }
            Global.toast.doToast(qsTr("Flight route imported"))
        }

        function onOpenVACRequest(vac) {
            Global.appWindow.raise()
            Global.appWindow.requestActivate()

            importVACDialog.vac = vac
            mapNameVAC.text = vac.name
            importVACDialog.open()
        }

        function onOpenWaypointRequest(waypoint) {
            Global.dialogLoader.active = false
            Global.dialogLoader.setSource("../dialogs/WaypointDescription.qml", {waypoint: waypoint})
            Global.dialogLoader.active = true
        }

        function onUnableToProcessText(txt) {
            Global.dialogLoader.active = false
            Global.dialogLoader.setSource("../dialogs/LongTextDialog.qml", {
                                              title: qsTr("Unable to import text item"),
                                              text: "<p>" + qsTr("The text item could not be interpreted.") + "</p>"
                                                    + "<p><strong>" + txt + "</strong></p>",
                                              standardButtons: Dialog.Ok
                                          })
            Global.dialogLoader.active = true
        }
    }

    Connections {
        target: VACLibrary

        function onImportTripKitStatus(percent) {
            if (percent < 1.0) {
                pbar.value = percent
                importTripKitWaitDialog.open()
            } else
                importTripKitWaitDialog.close()
            return
        }
    }

    LongTextDialog {
        id: chooseFRorWPDialog

        title: qsTr("Import Waypoint Data")
        text: qsTr("The file contains a list of waypoints. Import as a flight route or add to the waypoint library?")

        standardButtons: Dialog.Abort
        modal: true

        footer: DialogButtonBox {

            Button {
                text: qsTr("Route")
                flat: true

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    importManager.fileFunction = FileExchange.FlightRoute
                    chooseFRorWPDialog.close()
                    if (Navigator.flightRoute.size > 0)
                        importFlightRouteDialog.open()
                    else
                        importFlightRouteDialog.importRoute()
                }
            }

            Button {
                text: qsTr("Library")
                flat: true

                onClicked: {
                    PlatformAdaptor.vibrateBrief()
                    importManager.fileFunction = FileExchange.WaypointLibrary
                    chooseFRorWPDialog.close()
                    importWPLibraryDialog.open()
                    }
            }
        }

        onRejected: chooseFRorWPDialog.close()
    }

    CenteringDialog {
        id: importOpenAirDialog

        title: qsTr("Import Airspace Data")
        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true

        ColumnLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter a name for this map.")
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            TextInputField {
                id: mapNameOpenAir

                Layout.fillWidth: true
                focus: true

                onDisplayTextChanged: importOpenAirDialog.standardButton(DialogButtonBox.Ok).enabled = (displayText !== "")

                onAccepted: {
                    if (mapNameOpenAir.text === "")
                        return
                    importOpenAirDialog.accept()
                }
            }

            Label {
                id: openAirInfoLabel
                Layout.fillWidth: true
                visible: text !== ""

                wrapMode: Text.Wrap
                textFormat: Text.RichText
            }
        }

        onAboutToShow: importOpenAirDialog.standardButton(DialogButtonBox.Ok).enabled = (mapNameOpenAir.text !== "")

        onAccepted: importManager.importMap(importOpenAirDialog, mapNameOpenAir.text, Downloadable_Abstract.AviationMap)
    }

    CenteringDialog {
        id: importVACDialog

        title: qsTr("Import Visual Approach Chart")
        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true

        property var vac

        ColumnLayout {
            anchors.fill: parent

            // Delays evaluation and prevents binding loops
            Binding on implicitHeight {
                delayed: true    // Prevent intermediary values from being assigned
            }

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter a name for this chart. Existing approach charts with the same name will be overwritten.")
                wrapMode: Text.Wrap
            }

            TextInputField {
                id: mapNameVAC

                Layout.fillWidth: true
                focus: true

                onDisplayTextChanged: importVACDialog.standardButton(DialogButtonBox.Ok).enabled = (displayText !== "")

                onAccepted: {
                    if (mapNameVAC.text === "")
                        return
                    importVACDialog.accept()
                }
            }
        }

        onAboutToShow: importVACDialog.standardButton(DialogButtonBox.Ok).enabled = mapNameVAC.text !== ""

        onAccepted: {
            vac.name = mapNameVAC.text
            var errorString = VACLibrary.importVAC(vac)
            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }
            Global.toast.doToast( qsTr("Visual approach chart data imported") )
        }
    }

    CenteringDialog {
        id: importRasterMapDialog

        title: qsTr("Import Raster Map")
        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true

        ColumnLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter a name for this map.")
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            TextInputField {
                id: mapNameRaster

                Layout.fillWidth: true
                focus: true

                onDisplayTextChanged: importRasterMapDialog.standardButton(DialogButtonBox.Ok).enabled = (displayText !== "")

                onAccepted: {
                    if (mapNameRaster.text === "")
                        return
                    importRasterMapDialog.accept()
                }
            }
        }

        onAboutToShow: importRasterMapDialog.standardButton(DialogButtonBox.Ok).enabled = (mapNameRaster.text !== "")

        onAccepted: importManager.importMap(importRasterMapDialog, mapNameRaster.text, Downloadable_Abstract.BaseMapRaster)
    }

    CenteringDialog {
        id: importVectorMapDialog

        title: qsTr("Import Vector Map")
        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true

        ColumnLayout {
            anchors.fill: parent

            Label {
                Layout.fillWidth: true

                text: qsTr("Enter a name for this map.")
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            TextInputField {
                id: mapNameVector

                Layout.fillWidth: true
                focus: true

                onDisplayTextChanged: importVectorMapDialog.standardButton(DialogButtonBox.Ok).enabled = (displayText !== "")

                onAccepted: {
                    if (mapNameVector.text === "")

                        return
                    importVectorMapDialog.accept()
                }
            }
        }

        onAboutToShow: importVectorMapDialog.standardButton(DialogButtonBox.Ok).enabled = (mapNameVector.text !== "")


        onAccepted: importManager.importMap(importVectorMapDialog, mapNameVector.text, Downloadable_Abstract.BaseMapVector)

    }

    LongTextDialog {
        id: overwriteMapDialog

        property Dialog nameDialog
        property string name
        property int contentType

        title: qsTr("Overwrite Map?")
        standardButtons: Dialog.No | Dialog.Yes
        modal: true

        text: qsTr("The map <strong>%1</strong> already exists in the library. Do you wish to overwrite it?").arg(overwriteMapDialog.name)

        // Also called directly when there is no map to overwrite, in which case
        // the dialog is not shown.
        function doImport() {
            var errorString = ""
            if (importManager.fileFunction === FileExchange.OpenAir)
                errorString = DataManager.importOpenAir(importManager.filePath, overwriteMapDialog.name)
            else if (importManager.fileFunction === FileExchange.Cub)
                errorString = DataManager.importCub(importManager.filePath, overwriteMapDialog.name)
            else
                errorString = DataManager.import(importManager.filePath, overwriteMapDialog.name)

            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }

            switch (overwriteMapDialog.contentType) {
            case Downloadable_Abstract.BaseMapRaster:
                Global.toast.doToast( qsTr("Raster map imported") )
                break
            case Downloadable_Abstract.BaseMapVector:
                Global.toast.doToast( qsTr("Vector map imported") )
                break
            default:
                Global.toast.doToast( qsTr("Airspace data imported") )
            }
        }

        onAccepted: doImport()

        // Let the user choose another name
        onRejected: overwriteMapDialog.nameDialog.open()
    }

    CenteringDialog {
        id: importWPLibraryDialog

        title: qsTr("Import Waypoint Library")

        standardButtons: Dialog.Ok | Dialog.Cancel
        modal: true

        ColumnLayout {
            anchors.fill: parent

            WordWrappingCheckDelegate {
                id: skip
                Layout.fillWidth: true

                text: qsTr("Skip over waypoints that already exist in the library")
            }

        }

        onAccepted: {
            var errorString = WaypointLibrary.import(importManager.filePath, skip.checked)
            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }

            if (!(Global.stackView.currentItem instanceof WaypointLibraryPage)) {
                Global.stackView.pop()
                Global.stackView.push("../pages/WaypointLibraryPage.qml")
            }
            Global.toast.doToast( qsTr("Waypoints imported") )
        }
    }

    LongTextDialog {
        id: importFlightRouteDialog

        title: qsTr("Import Flight Route?")
        standardButtons: Dialog.No | Dialog.Yes
        modal: true

        text: qsTr("This will overwrite the current route. Once overwritten, the current flight route cannot be restored.")

        // Also called directly when there is no current route to overwrite,
        // in which case the dialog is not shown.
        function importRoute() {
            var errorString = ""


            if (importManager.fileFunction === FileExchange.FlightRoute)
                errorString = Navigator.flightRoute.load(importManager.filePath)

            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }
            if (!(Global.stackView.currentItem instanceof FlightRouteEditor)) {
                Global.stackView.pop()
                Global.stackView.push("../pages/FlightRouteEditor.qml")
            }
            Global.toast.doToast( qsTr("Flight route imported") )
        }

        onAccepted: importRoute()
    }

    LongTextDialog {
        id: importTripKitDialog


        title: qsTr("Import Trip Kit?")
        standardButtons: Dialog.No | Dialog.Yes
        modal: true

        text: qsTr("This might overwrite some approach charts.")

        onAccepted: {
            importTripKitDialog.close()

            var errorString = VACLibrary.importTripKit(importManager.filePath)
            if (errorString !== "") {
                errLbl.text = errorString
                errorDialog.open()
                return
            }
            Global.toast.doToast( qsTr("Trip kit imported") )
        }
    }

    LongTextDialog {
        id: importFlightLogJSONDialog

        title: qsTr("Import Flight Log?")
        standardButtons: Dialog.No | Dialog.Yes
        modal: true

        text: qsTr("This will import flight log entries from the file. Flights already present in the log will be skipped.")

        onAccepted: {
            PlatformAdaptor.vibrateBrief()

            const result = FlightLog.importFromJSON(importManager.filePath)
            if (result.error !== "") {
                errLbl.text = result.error
                errorDialog.open()
                return
            }
            Global.toast.doToast(result.message)
        }
    }

    CenteringDialog {
        id: errorDialog

        standardButtons: Dialog.Cancel
        modal: true

        title: qsTr("Data Import Error")

        Label {
            id: errLbl

            width: importFlightRouteDialog.availableWidth

            wrapMode: Text.Wrap
            textFormat: Text.StyledText
        }
    }

    CenteringDialog {
        id: importTripKitWaitDialog
        title: qsTr("Stand by")

        modal: true
        closePolicy: Popup.NoAutoClose

        ColumnLayout {
            anchors.fill: parent

            Label {
                id: txtLbl
                Layout.fillWidth: true

                text: qsTr("Extracting and converting files from the trip kit. Please do not interrupt or close the app.")
                wrapMode: Text.Wrap
                textFormat: Text.StyledText
            }

            Item {
                implicitHeight: txtLbl.font.pixelSize
            }

            ProgressBar {
                id: pbar
                Layout.fillWidth: true
                value: 0.0
            }

        }
    }
}
