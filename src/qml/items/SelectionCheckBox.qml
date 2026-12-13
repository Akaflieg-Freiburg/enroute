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

import QtQuick
import QtQuick.Controls.Material

import akaflieg_freiburg.enroute

// Checkbox at the left of a list row, shown in selection mode, see
// ListSelection. A row that is also used outside lists with a selection mode
// sets selection to null; the checkbox then stays hidden.

CheckBox {
    id: box

    required property ListSelection selection

    // Key of the row
    required property string key

    visible: selection !== null && selection.active

    // Not checkable: a click would set checked itself and break the binding
    // below, so that later changes of the selection, by a tap on the row, no
    // longer show
    checkable: false
    checked: selection !== null && selection.contains(key)

    onClicked: {
        PlatformAdaptor.vibrateBrief()
        box.selection.toggle(box.key)
    }
}
