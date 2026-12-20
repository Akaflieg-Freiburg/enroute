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

pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls.Material
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../items"

CenteringDialog {
    id: dlg
    title: qsTr("Save Aircraft…")

    modal: true

    standardButtons: DialogButtonBox.Cancel | DialogButtonBox.Save

    // Focus the name field on open so the user can type immediately.
    defaultFocusItem: fileName

    Component {
        id: fileDelegate

        ItemDelegate {
            id: idel
            required property string name
            text: idel.name
            icon.source: "/icons/material/ic_airplanemode_active.svg"

            // The delegate is created before the view parents it
            width: parent ? parent.width : 0

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                dlg.finalFileName = idel.name
                dlg.close()
                overwriteDialog.open()
            }
        }

    }

    ColumnLayout {
        width: dlg.availableWidth

        Label {
            Layout.fillWidth: true

            text: qsTr("Enter a name or choose an existing name from the list below.")
            wrapMode: Text.Wrap
            textFormat: Text.StyledText
        }

        TextInputField {
            id: fileName

            Layout.fillWidth: true
            focus: true

            onDisplayTextChanged: dlg.standardButton(DialogButtonBox.Save).enabled = (displayText !== "")

            onAccepted: {
                if (fileName.text === "")
                    return
                dlg.accept()
            }
        }

        DecoratedListView {
            id: lView

            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: contentHeight

            clip: true
            // The name that is being typed doubles as a filter, so that the
            // list narrows down to the entries that would be overwritten.
            model: NameFilterProxyModel {
                sourceModel: Librarian.aircraftModel
                filter: fileName.displayText
            }

            delegate: fileDelegate
        }

    } // ColumnLayout

    onOpened: {
        fileName.text = Navigator.aircraft.name
        dlg.standardButton(DialogButtonBox.Save).enabled = (fileName.text !== "")
    }

    onRejected: {
        dlg.close()
    }

    onAccepted: {
        if (fileName.text === "")
            return
        dlg.finalFileName = fileName.text
        if (Librarian.exists(Librarian.Aircraft, dlg.finalFileName))
            overwriteDialog.open()
        else
            saveToLibrary()
    }

    Component.onCompleted: dlg.standardButton(DialogButtonBox.Save).enabled = (fileName.text !== "")

    // This is the name of the file that openFromLibrary will open
    property string finalFileName;

    function saveToLibrary() {
        var errorString = Navigator.aircraft.save(Librarian.fullPath(Librarian.Aircraft, dlg.finalFileName))
        if (errorString !== "") {
            lbl.text = errorString
            fileError.open()
        } else {
            Librarian.aircraftModel.refresh()
            Global.toast.doToast(qsTr("Aircraft %1 saved").arg(dlg.finalFileName))
        }
    }

    CenteringDialog {
        id: fileError

        modal: true
        title: qsTr("An Error Occurred…")
        standardButtons: Dialog.Ok

        DecoratedScrollView{
            id: sv
            anchors.fill: parent

            contentHeight: lbl.height
            contentWidth: fileError.availableWidth

            // The visibility behavior of the vertical scroll bar is a little complex.
            // The following code guarantees that the scroll bar is shown initially. If it is not used, it is faded out after half a second or so.
            ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
            ScrollBar.vertical.policy: (height < contentHeight) ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded

            clip: true

            Label {
                id: lbl
                width: dlg.availableWidth
                textFormat: Text.StyledText
                wrapMode: Text.Wrap
                onLinkActivated: (link) => {
                    PlatformAdaptor.vibrateBrief()
                    Global.openExternally(link)
                }
            } // Label
        } // DecoratedScrollView

    }  // Dialog: fileError

    LongTextDialog {
        id: overwriteDialog

        title: qsTr("Overwrite Aircraft?")
        text: qsTr("The aircraft <strong>%1</strong> already exists in the library. Do you wish to overwrite it?").arg(dlg.finalFileName)

        standardButtons: Dialog.No | Dialog.Yes

        onAccepted: {
            dlg.saveToLibrary()
        }

        onRejected: {
            overwriteDialog.close()
            dlg.open()
        }

    } // Dialog: overwriteDialog

} // Dialog
