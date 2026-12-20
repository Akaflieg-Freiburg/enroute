/***************************************************************************
 *   Copyright (C) 2024 by Stefan Kebekus                                  *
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

CenteringDialog {
    id: privacyWarning

    // Address of a web site, or a "mailto:" link
    required property string url

    // Explains why the web site is opened. If empty, a generic text is shown.
    property string text: ""

    readonly property bool isEMail: url.startsWith("mailto:")
    readonly property string host: url.replace(/^https?:\/\//i, "").replace(/[\/?#].*$/, "")

    modal: true

    title: qsTr("Privacy warning")

    ColumnLayout {
        anchors.fill: parent

        DecoratedScrollView{
            Layout.fillHeight: true
            Layout.fillWidth: true

            contentWidth: availableWidth // Disable horizontal scrolling

            clip: true

            Label {
                id: lbl
                text: privacyWarning.isEMail
                      ? "<p>"
                        + qsTr("<strong>Enroute Flight Navigation</strong> will ask your system to open an external e-mail app.")
                        + " " + qsTr("The authors of <strong>Enroute Flight Navigation</strong> do not control that app, and do not know what data it collects or how that data is processed.")
                        + "</p>"
                        + "<p>"
                        + qsTr("With the click on OK, you consent to opening the e-mail app on your device.")
                        + "</p>"
                      : "<p>"
                        + (privacyWarning.text !== "" ? privacyWarning.text : qsTr("<strong>Enroute Flight Navigation</strong> will ask your system to open an external web site at <strong>%1</strong>.").arg(privacyWarning.host))
                        + " " + qsTr("The authors of <strong>Enroute Flight Navigation</strong> do not control the external website.")
                        + " " + qsTr("They do not know what data it collects or how that data is processed.")
                        + "</p>"
                        + "<p>"
                        + " " + qsTr("With the click on OK, you consent to Enroute accessing the external site from your device.")
                        + " " + qsTr("Click OK only if you agree with the terms and privacy policies of that site.")
                        + "</p>"

                width: privacyWarning.availableWidth
                textFormat: Text.RichText
                wrapMode: Text.Wrap
            }
        }

        Item {
            Layout.preferredHeight: lbl.font.pixelSize
        }

        WordWrappingCheckDelegate {
            id: alwaysOpen

            Layout.fillWidth: true

            text: qsTr("Always open external web sites and apps, do not ask again")
            checked: GlobalSettings.alwaysOpenExternalWebsites
        }
    }

    standardButtons: Dialog.Cancel|Dialog.Ok

    onAccepted: {
        GlobalSettings.alwaysOpenExternalWebsites = alwaysOpen.checked
        Qt.openUrlExternally(url)
    }
}
