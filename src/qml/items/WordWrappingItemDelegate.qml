/***************************************************************************
 *   Copyright (C) 2019-2022 by Stefan Kebekus                             *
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

// This is a version of ItemDelegate that does word wrapping in the text

ItemDelegate {
    id: itemDelegate

    // If true, icon and text are drawn as if the delegate were disabled,
    // while it still takes presses, for instance a long press that starts a
    // selection mode
    property bool dimmed: false

    contentItem: RowLayout {
        Button {
            background: Item { }
            icon.source: itemDelegate.icon.source

            // Only while dimmed; otherwise the colour of the style applies
            Binding on icon.color {
                when: itemDelegate.dimmed
                value: itemDelegate.Material.hintTextColor
            }
            onClicked: itemDelegate.clicked()
        }

        Item { // Spacer
            Layout.preferredWidth: 5
        }

        Label { // Text
            Layout.fillWidth: true
            text: itemDelegate.text
            wrapMode: Text.Wrap

            Binding on color {
                when: itemDelegate.dimmed
                value: itemDelegate.Material.hintTextColor
            }
        }
    }

}
