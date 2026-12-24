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
import QtQuick.Layouts

import akaflieg_freiburg.enroute
import "../items"

/* Flight log entry editor dialog
 *
 * Usage: call edit() with the flight to edit, or addFlight() for a new
 * flight. Both open the dialog; the property isNewFlight tells which of the
 * two it was. OK emits applied() and leaves the dialog open. The handler
 * reads the property editedFlight, the flight as the user edited it; it has
 * the UUID of the flight that was given to edit(). The handler saves the
 * flight and calls accept() if that succeeds. Otherwise the dialog stays
 * open with the user's input, so that the user can try again or cancel.
 *
 * All dates and times are UTC. The date is the date of the takeoff. The other
 * times are placed around the takeoff, and a marker such as "+1 Sat 22 Nov"
 * next to a time shows when it falls on another day. The rules are those of
 * the C++ class FlightEditor: the fields of this dialog show its text
 * properties and write every change back.
 */

CenteringDialog {
    id: flightEditorDialog

    // The flight as it will be saved. The day markers and the lines at the
    // bottom of the dialog show this flight.
    readonly property flight editedFlight: editor.result

    // True if the dialog was opened with addFlight(), false if it was opened
    // with edit(). Read it only; edit() and addFlight() set it.
    property bool isNewFlight: false

    modal: true

    // Open the dialog for a flight of the flight log
    function edit(flight: flight) {
        isNewFlight = false
        editor.edit(flight)
        open()
    }

    // Open the dialog for a new flight. The arguments are what is known
    // about the flight already; each of them may be empty.
    function addFlight(departure: string, arrival: string, callsign: string) {
        isNewFlight = true
        editor.editNewFlight(departure, arrival, callsign)
        open()
    }

    FlightEditor {
        id: editor

        // For a new flight, the date follows the takeoff time until the user
        // picks a date
        onDateChanged: dateField.date = editor.date
    }

    onAboutToShow: {
        // The fields keep the content of the last flight. Show the flight
        // that edit() or addFlight() has just handed to the editor.
        dateField.date = editor.date
        offBlockField.text = editor.offBlock
        startField.text = editor.takeoff
        landingField.text = editor.landing
        onBlockField.text = editor.onBlock

        depField.text = editor.departure
        arrField.text = editor.arrival
        pilotField.text = editor.pilot
        callsignField.text = editor.callsign
        commentsField.text = editor.comments
        landingsField.text = editor.landings

        // A new flight usually has its departure filled in already. The
        // takeoff time is then the first mandatory field that is empty.
        defaultFocusItem = editor.dateIsAutomatic && depField.text.trim() !== "" ? startField : depField

        // The dialog is reused. Start at the top, not where the last flight
        // was left. Without the focus set here, the dialog gives the focus
        // back to the field that had it last, and scrolls to that field.
        defaultFocusItem.focus = true
        const flickable = scrollView.contentItem as Flickable
        if (flickable !== null)
            flickable.contentY = 0
    }

    // Field for a time of day. Accepts the formats of
    // FlightEditor.isValidTime() and shows the time as "HH:mm" once the input
    // is finished. Typing a complete time, or pressing Return, moves the
    // focus to nextField. The text is red if it is not a valid time, or if
    // the time lies in the future. If the time is not on the day of the
    // takeoff, a marker such as "+1 Sat 22 Nov" appears at the right end of
    // the field, left of the clear button.
    component TimeField: TextInputField {
        id: timeField

        // The editor, for its functions that check and format a time
        required property FlightEditor flightEditor

        // What the editor makes of the text: the time as it will be saved,
        // whether the text is acceptable, whether the time lies in the
        // future, and its distance in days from the takeoff
        required property flightEditTime info

        // Field that gets the focus next, or null
        property Item nextField: null

        // If true, the time must be given
        property bool mandatory: false

        // True if a mandatory time is not given. The placeholder is then
        // red, like the text of a time that is not valid.
        readonly property bool missing: mandatory && text.trim() === ""

        function advance(): bool {
            if (nextField === null)
                return false
            nextField.forceActiveFocus()
            return true
        }

        Layout.fillWidth: true
        Layout.alignment: Qt.AlignBaseline

        // Leave room for the day marker
        rightPadding: clearButtonSpace + (dayMarker.text === "" ? 0 : dayMarker.implicitWidth + 0.5 * font.pixelSize)

        placeholderText: qsTr("hh:mm")
        inputMethodHints: Global.timeInputHint

        // Digits and colon only. This filters the input; whether the text is
        // a time is decided by FlightEditor.isValidTime(). Do not put the format
        // of a time here: half-typed input would then not be acceptable, and
        // editingFinished() would not be emitted for it.
        validator: RegularExpressionValidator { regularExpression: /[0-9:]{0,5}/ }

        EnterKey.type: nextField === null ? Qt.EnterKeyDefault : Qt.EnterKeyNext
        color: info.acceptable && !info.inFuture ? Material.foreground : Global.errorColor

        // Advance only if the user typed at the end of the text, so that
        // editing in the middle of a time never moves the focus away
        onTextEdited: {
            if (cursorPosition === text.length
                    && /^(\d{4}|\d{1,2}:\d{2})$/.test(text.trim())
                    && flightEditor.isValidTime(text))
                advance()
        }
        onEditingFinished: {
            const normalized = flightEditor.normalizedTime(text)
            if (normalized !== text)
                text = normalized
        }
        Keys.onReturnPressed: event => event.accepted = advance()
        Keys.onEnterPressed: event => event.accepted = advance()

        // Otherwise the colour of the style applies
        Binding on placeholderTextColor {
            when: timeField.missing
            value: Global.errorColor
        }

        // Width of a time, to decide whether the long day marker fits
        TextMetrics {
            id: timeMetrics
            font: timeField.font
            text: "00:00"
        }

        // The day marker: "+1 Sat 22 Nov" if that leaves room for the time,
        // otherwise only "+1". Empty if the time is on the day of the
        // takeoff.
        Label {
            id: dayMarker

            // U+2212 is the minus sign
            readonly property string days: timeField.info.dayOffset > 0 ? "+" + timeField.info.dayOffset
                                                                        : "\u2212" + (-timeField.info.dayOffset)
            readonly property string longText: {
                // The UTC day, as a local date object for formatting
                const time = timeField.info.time
                const day = new Date(time.getUTCFullYear(), time.getUTCMonth(), time.getUTCDate())
                //: Format of the date in the marker next to a time that falls
                //: on another day than the takeoff, as in "+1 Sat 22 Nov".
                //: See QDate::toString() for the format characters.
                const dayString = day.toLocaleDateString(Qt.locale(), qsTr("ddd d MMM"))
                //: Marker next to a time that falls on another day than the
                //: takeoff. %1 is the difference in days ("+1"), %2 the date.
                return qsTr("%1 %2").arg(days).arg(dayString)
            }

            anchors.right: parent.right
            anchors.rightMargin: timeField.clearButtonSpace
            anchors.baseline: parent.baseline

            color: Material.accentColor
            font.pixelSize: 0.9 * timeField.font.pixelSize
            text: {
                if (timeField.info.dayOffset === 0)
                    return ""
                const room = timeField.width - timeField.leftPadding - timeField.clearButtonSpace
                           - 0.5 * timeField.font.pixelSize - timeMetrics.advanceWidth
                return longMetrics.advanceWidth <= room ? longText : days
            }

            TextMetrics {
                id: longMetrics
                font: dayMarker.font
                text: dayMarker.longText
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0.5 * flightEditorDialog.font.pixelSize

        DecoratedScrollView {
            id: scrollView

            // Scroll no further than necessary to show the focused field, with
            // a margin, so that the field stays clear of the "more"
            // indicators. The fields are children of the grid, so their y is a
            // position in the scrolled content. The height handler runs before
            // the contentItem is resized, hence availableHeight rather than
            // the height of the contentItem.
            function ensureFocusVisible() {
                const control = ApplicationWindow.activeFocusControl
                const flickable = contentItem as Flickable
                if (control === null || flickable === null || control.parent !== grid)
                    return
                const margin = font.pixelSize
                let y = flickable.contentY
                if (control.y + control.height + margin > y + availableHeight)
                    y = control.y + control.height + margin - availableHeight
                if (control.y - margin < y)
                    y = control.y - margin
                flickable.contentY = Math.max(0, Math.min(y, contentHeight - availableHeight))
            }

            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth

            clip: true

            // The virtual keyboard came up, the status lines below changed
            // size, or the focus moved to another field (by auto-advance or
            // the Next key)
            onHeightChanged: ensureFocusVisible()
            ApplicationWindow.onActiveFocusControlChanged: ensureFocusVisible()

            GridLayout {
                id: grid

                width: flightEditorDialog.availableWidth
                columns: 2

                // The placeholder text of a Material text field moves onto the
                // upper border of the field once the field has focus or content,
                // and sticks out above the field by half its height. Leave enough
                // room that it stays clear of the field above.
                rowSpacing: 0.85 * flightEditorDialog.font.pixelSize

                Label {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    text: qsTr("Location")
                    font.pixelSize: 1.2 * flightEditorDialog.font.pixelSize
                    font.bold: true
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Departure")
                }
                TextInputField {
                    id: depField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    Layout.minimumWidth: font.pixelSize * 5
                    placeholderText: qsTr("e.g. EDTF")
                    inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
                    // displayText includes what the input method has not
                    // committed yet, so that the warning about an empty field
                    // goes away with the first character
                    onDisplayTextChanged: editor.departure = displayText
                    EnterKey.type: Qt.EnterKeyNext
                    Keys.onReturnPressed: arrField.forceActiveFocus()
                    Keys.onEnterPressed: arrField.forceActiveFocus()
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Arrival")
                }
                TextInputField {
                    id: arrField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    Layout.minimumWidth: font.pixelSize * 5
                    placeholderText: qsTr("e.g. EDFE")
                    inputMethodHints: Qt.ImhUppercaseOnly | Qt.ImhNoPredictiveText
                    // displayText: see the departure field
                    onDisplayTextChanged: editor.arrival = displayText
                    // Skip the date: it is read-only, and the keyboard would go
                    // away
                    EnterKey.type: Qt.EnterKeyNext
                    Keys.onReturnPressed: offBlockField.forceActiveFocus()
                    Keys.onEnterPressed: offBlockField.forceActiveFocus()
                }

                Label {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    Layout.topMargin: font.pixelSize / 2
                    text: qsTr("Date and Time (UTC)")
                    font.pixelSize: 1.2 * flightEditorDialog.font.pixelSize
                    font.bold: true
                }

                Label {
                    id: dateLabel
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Takeoff date")
                }
                DateInput {
                    id: dateField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    utc: true
                    //: Format of the takeoff date in the flight editor. See
                    //: QDate::toString() for the format characters.
                    displayFormat: qsTr("ddd, d MMM yyyy")
                    color: editor.dateValid ? dateLabel.color : Global.errorColor
                    onDateEdited: editor.pickDate(date)
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Off-Block")
                }
                TimeField {
                    id: offBlockField
                    flightEditor: editor
                    info: editor.offBlockTime
                    nextField: startField
                    onTextChanged: editor.offBlock = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Takeoff")
                }
                TimeField {
                    id: startField
                    flightEditor: editor
                    info: editor.takeoffTime
                    nextField: landingField
                    mandatory: true
                    onTextChanged: editor.takeoff = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Landing")
                }
                TimeField {
                    id: landingField
                    flightEditor: editor
                    info: editor.landingTime
                    nextField: onBlockField
                    onTextChanged: editor.landing = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("On-Block")
                }
                TimeField {
                    id: onBlockField
                    flightEditor: editor
                    info: editor.onBlockTime
                    onTextChanged: editor.onBlock = text
                }

                Label {
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    Layout.topMargin: font.pixelSize / 2
                    text: qsTr("Details")
                    font.pixelSize: 1.2 * flightEditorDialog.font.pixelSize
                    font.bold: true
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Pilot")
                }
                TextInputField {
                    id: pilotField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    placeholderText: qsTr("Name")
                    onTextChanged: editor.pilot = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Aircraft")
                }
                TextInputField {
                    id: callsignField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    placeholderText: qsTr("Callsign")
                    onTextChanged: editor.callsign = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Comments")
                }
                TextInputField {
                    id: commentsField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    onTextChanged: editor.comments = text
                }

                Label {
                    Layout.alignment: Qt.AlignBaseline
                    text: qsTr("Landings")
                }
                TextInputField {
                    id: landingsField
                    Layout.fillWidth: true
                    Layout.alignment: Qt.AlignBaseline
                    placeholderText: qsTr("Number of landings")
                    inputMethodHints: Global.digitsInputHint
                    // Digits only. This filters the input; whether the text
                    // is acceptable is decided by the editor.
                    validator: IntValidator { bottom: 1; top: 99 }
                    color: editor.landingsAcceptable ? dateLabel.color : Global.errorColor
                    onTextChanged: editor.landings = text
                }
            }
        }

        // The two status lines are not part of the scrolled content: they
        // stay in view next to the OK button, and the "more" indicator of the
        // scroll view never covers them. If the dialog is too short, only the
        // scroll view shrinks.

        // Errors, or else warnings
        Label {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            visible: text !== ""
            color: Global.errorColor
            wrapMode: Text.Wrap
            text: {
                const errors = editor.errors
                const warnings = editor.warnings
                //: Prefix of the list of problems in the flight editor. The
                //: list is a heading-like enumeration, so only singular and
                //: plural are distinguished.
                if (errors.length === 1)
                    return qsTr("Error: %1").arg(errors[0])
                if (errors.length > 1)
                    return qsTr("Errors: %1").arg(errors.join(" • "))
                if (warnings.length === 1)
                    return qsTr("Warning: %1").arg(warnings[0])
                if (warnings.length > 1)
                    return qsTr("Warnings: %1").arg(warnings.join(" • "))
                return ""
            }
        }

        // Calculated values (read-only), once the flight can be saved
        Label {
            Layout.fillWidth: true
            Layout.minimumHeight: implicitHeight
            visible: text !== ""
            wrapMode: Text.Wrap
            text: {
                if (!editor.acceptableInput)
                    return ""
                const parts = editor.result.calculatedValues(Navigator.aircraft)
                // Separated by " • " as elsewhere in the app. As in the list
                // of flights, the space after the "•" is the only place for a
                // line break.
                return parts.map(part => part.replace(/ /g, " ")).join(" • ")
            }
        }
    }

    footer: DialogButtonBox {

        Button {
            text: qsTr("Cancel")
            flat: true
            DialogButtonBox.buttonRole: DialogButtonBox.RejectRole
        }

        Button {
            text: qsTr("OK")
            flat: true
            // Not AcceptRole: that would close the dialog before the flight is
            // saved, see the usage note at the top of this file
            DialogButtonBox.buttonRole: DialogButtonBox.ApplyRole
            enabled: editor.acceptableInput
        }
    }

}
