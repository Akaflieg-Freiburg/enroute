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

// The export formats of the flight log page: "… to ForeFlight CSV file",
// "… to Flight Log JSON file" and, for a single flight, "… to IGC file".
// Works as a submenu (set title) and as a menu of its own (call open()).
// Emits chosen() with "csv", "json" or "igc". As a submenu it does not close
// its parent menu: the handler of chosen() does that.

AutoSizingMenu {
    id: formatMenu

    // The formats to offer, in this order
    property list<string> formats: ["csv", "json"]

    // Set to false to disable "… to IGC file", for a flight without a track
    property bool igcEnabled: true

    signal chosen(string format)

    // The texts keep the translation context of FlightLogPage, where they
    // were translated before this component existed.
    function formatText(format: string): string {
        switch (format) {
        case "csv":
            return qsTranslate("FlightLogPage", "… to ForeFlight CSV file")
        case "json":
            return qsTranslate("FlightLogPage", "… to Flight Log JSON file")
        case "igc":
            return qsTranslate("FlightLogPage", "… to IGC file")
        }
        return ""
    }

    Instantiator {
        model: formatMenu.formats

        delegate: MenuItem {
            required property string modelData

            text: formatMenu.formatText(modelData)
            enabled: (modelData !== "igc") || formatMenu.igcEnabled

            onTriggered: {
                PlatformAdaptor.vibrateBrief()
                highlighted = false
                formatMenu.chosen(modelData)
            }
        }

        onObjectAdded: (index, object) => formatMenu.insertItem(index, object as MenuItem)
        onObjectRemoved: (index, object) => formatMenu.removeItem(object as MenuItem)
    }
}
