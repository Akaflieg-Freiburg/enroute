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

import akaflieg_freiburg.enroute

Menu {
    id: menu

    // Close on release outside rather than on press outside. The Android back
    // gesture delivers a touch press at the screen edge before the gesture is
    // recognised and cancelled; with CloseOnPressOutside that press closed the
    // menu, and the Back key that followed then popped the page below or quit
    // the app. See also CenteringDialog.qml.
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnReleaseOutside

    bottomMargin: SafeInsets.bottom
    leftMargin: Math.max(SafeInsets.left, 75)
    rightMargin: SafeInsets.right
    topMargin: SafeInsets.top

    // As wide as the widest entry, but no wider than the window: on narrow
    // screens, long entries are elided instead of running off the screen and
    // taking the submenu arrows with them.
    width: {
        var result = 0;

        for (let i = 0; i < count; ++i) {
            const item = itemAt(i);
            if (item.implicitWidth !== undefined) {
                result = Math.max(item.implicitWidth, result);
            }
        }
        if (Global.appWindow !== null) {
            result = Math.min(result, Global.appWindow.width - leftMargin - rightMargin);
        }
        return result;
    }

}
