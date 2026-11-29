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

// The selection of a page's selection mode, as on the Flight Log page: a long
// press on a row starts the mode with that row selected (startWith()), a
// header button starts it with nothing selected (start()), taps then add or
// remove rows, and the header (SelectionHeader) shows an X, the number of
// selected rows and the actions on them.
//
// Rows are identified by keys, not by row numbers, so that the selection
// survives sorting and filtering. A key is a string that is unique in the
// list, for instance a UUID or a file name.
//
// The selection follows the list: a row that leaves the list is deselected,
// so that the actions only operate on rows that are on screen. For a list
// over an item model, set model and keyRole; a row that the model removes,
// also through the filter of a proxy model, is then deselected
// automatically. A list over a plain array calls retainOnly() whenever the
// array changes.
//
// Pages call handleBack() from their own handleBack() (see main.qml), so that
// Back and Escape end the selection mode before they close the page.

QtObject {
    id: selection

    // True in selection mode
    property bool active: false

    // Keys of the selected rows
    property list<string> keys: []

    // Number of selected rows
    readonly property int count: keys.length

    // Item model of the list, typically a NameFilterProxyModel, and the role
    // that holds a row's key. Leave model null for a list over an array.
    property var model: null
    property int keyRole: -1

    function contains(key: string): bool {
        return selection.keys.indexOf(key) >= 0
    }

    function toggle(key: string) {
        if (selection.contains(key))
            selection.keys = selection.keys.filter(k => k !== key)
        else
            selection.keys = selection.keys.concat([key])
    }

    // Starts the selection mode with nothing selected; for a header button
    function start() {
        selection.active = true
    }

    // Starts the selection mode with key selected; for a long press on a row
    function startWith(key: string) {
        selection.active = true
        if (!selection.contains(key))
            selection.keys = selection.keys.concat([key])
    }

    // Ends the selection mode
    function clear() {
        selection.active = false
        selection.keys = []
    }

    // Ends the selection mode, if active. Returns true if it was active.
    function handleBack(): bool {
        if (!selection.active)
            return false
        selection.clear()
        return true
    }

    // Deselects all keys that are not in validKeys
    function retainOnly(validKeys: list<string>) {
        if (selection.keys.length === 0)
            return
        selection.keys = selection.keys.filter(k => validKeys.indexOf(k) >= 0)
    }

    readonly property Connections modelWatcher: Connections {
        target: selection.model

        function onRowsAboutToBeRemoved(parent, first, last) {
            if (selection.keys.length === 0)
                return
            const leaving = []
            for (let row = first; row <= last; ++row)
                leaving.push(selection.model.data(selection.model.index(row, 0), selection.keyRole))
            selection.keys = selection.keys.filter(k => leaving.indexOf(k) < 0)
        }

        function onModelAboutToBeReset() {
            selection.keys = []
        }
    }
}
