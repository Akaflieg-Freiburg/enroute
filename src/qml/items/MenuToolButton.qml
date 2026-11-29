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

// The "⋯" button of a list row. It creates its menu when first opened. A menu
// created with every row made up most of the row's creation cost and slowed
// down scrolling through long lists. Assign the menu inline,
// `menu: AutoSizingMenu { … }`; it keeps the context of the row, so it can
// refer to the row's ids (the file needs "pragma ComponentBehavior: Bound"
// for that). Once created, the menu lives as long as the row.

ToolButton {
    id: menuButton

    property Component menu: null

    icon.source: "/icons/material/ic_more_horiz.svg"

    onClicked: {
        PlatformAdaptor.vibrateBrief()
        menuLoader.active = true
        const loadedMenu = menuLoader.item as Menu
        loadedMenu.open()
    }

    Loader {
        id: menuLoader

        active: false
        sourceComponent: menuButton.menu
    }
}
