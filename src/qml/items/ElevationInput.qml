/***************************************************************************
 *   Copyright (C) 2019-2023 by Stefan Kebekus                             *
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


// Set currentIndex to 0 for "feet" and 1 for "meter"

StackLayout {
    id: stackLayout


    property double valueMeter: NaN

    function setTexts() {
        if (isNaN(valueMeter)) {
            ft_d.text = ""
            m_d.text = ""
            return
        }

        ft_d.text = Math.round(stackLayout.valueMeter*3.281)
        m_d.text = Math.round(stackLayout.valueMeter)
    }

    Component.onCompleted: setTexts()
    onCurrentIndexChanged: setTexts()
    onValueMeterChanged: setTexts()

    RowLayout { // feet
        id: ft

        Layout.fillWidth: true
        Layout.alignment: Qt.AlignBaseline

        TextInputField {
            id: ft_d

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignBaseline
            inputMethodHints: Global.digitsInputHint
            validator: IntValidator {
                bottom: -3000
                top: 24000
            }
            color: (acceptableInput ? colorGlean.color : Global.errorColor)

            onEditingFinished: {
                if (ft_d.acceptableInput)
                    stackLayout.valueMeter = Number.fromLocaleString(Qt.locale(), ft_d.text)/3.281
                else
                    stackLayout.valueMeter = NaN
            }
        }
        Label {
            id: colorGlean
            text: "ft"
        }
    }

    RowLayout { // meter
        id: d
        Layout.fillWidth: true
        Layout.alignment: Qt.AlignBaseline

        TextInputField {
            id: m_d

            Layout.fillWidth: true
            Layout.alignment: Qt.AlignBaseline
            validator: IntValidator {
                bottom: -1000
                top: 8000
            }
            color: (acceptableInput ? colorGlean.color : Global.errorColor)

            readonly property double numValue: Number.fromLocaleString(Qt.locale(), text)
            onEditingFinished: {
                if (m_d.acceptableInput)
                    stackLayout.valueMeter = Number.fromLocaleString(Qt.locale(), m_d.text)

                else
                    stackLayout.valueMeter = NaN
            }
        }
        Label { text: "m" }
    }
}
