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

import akaflieg_freiburg.enroute

// Page header for a list page with a selection mode, see ListSelection.
//
// Outside selection mode: back arrow, page title, a button that starts the
// selection mode, and normalActions (typically the ⋮ menu). In selection mode:
// an X that ends the selection mode, the number of selected rows, and
// selectionActions, which are icon buttons (SelectionActionButton) for the
// actions on the selection, as in the selection bars of mail apps.

PageHeader {
    id: header

    required property ListSelection selection

    // True if the list has rows that can be selected. Without them, there is
    // no button to start the selection mode.
    required property bool selectable

    // Title outside selection mode
    property string title

    // Title in selection mode while nothing is selected, such as
    // "Select flights"
    property string emptySelectionTitle

    // Buttons at the right end, outside and in selection mode
    property list<Item> normalActions
    property list<Item> selectionActions

    height: 60 + SafeInsets.top
    leftPadding: SafeInsets.left
    rightPadding: SafeInsets.right
    topPadding: SafeInsets.top

    ToolButton {
        id: leftButton

        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter

        display: AbstractButton.IconOnly
        text: header.selection.active ? qsTr("End Selection") : qsTr("Back")
        icon.source: header.selection.active ? "/icons/material/ic_clear.svg" : "/icons/material/ic_arrow_back.svg"
        ToolTip.visible: hovered
        ToolTip.text: text
        ToolTip.delay: Application.styleHints.mousePressAndHoldInterval

        onClicked: {
            PlatformAdaptor.vibrateBrief()
            if (header.selection.active)
                header.selection.clear()
            else
                Global.stackView.pop()
        }
    }

    Label {
        id: titleLabel

        anchors.verticalCenter: parent.verticalCenter

        anchors.left: parent.left
        anchors.leftMargin: 72
        anchors.right: actionRow.left

        text: {
            if (!header.selection.active)
                return header.title
            if (header.selection.count === 0)
                return header.emptySelectionTitle
            //: Page header in selection mode. %1 is the number of selected
            //: rows. Label form, so that the words do not depend on the
            //: number.
            return qsTr("Selected: %1").arg(header.selection.count)
        }
        elide: Label.ElideRight
        font.pixelSize: 20
        verticalAlignment: Qt.AlignVCenter
    }

    Row {
        id: actionRow

        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter

        // Alternative to the long press on a row, which is hard to discover
        ToolButton {
            visible: header.selectable && !header.selection.active

            display: AbstractButton.IconOnly
            text: qsTr("Start Selection")
            icon.source: "/icons/material/ic_checklist.svg"
            ToolTip.visible: hovered
            ToolTip.text: text
            ToolTip.delay: Application.styleHints.mousePressAndHoldInterval

            onClicked: {
                PlatformAdaptor.vibrateBrief()
                header.selection.start()
            }
        }

        Row {
            visible: !header.selection.active
            children: header.normalActions
        }

        Row {
            visible: header.selection.active
            children: header.selectionActions
        }
    }
}
