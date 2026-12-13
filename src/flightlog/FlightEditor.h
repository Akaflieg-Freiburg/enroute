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

#pragma once

#include <QObject>
#include <QQmlEngine>

#include "flightlog/Flight.h"
#include "flightlog/FlightEdit.h"

namespace Flightlog {

/*! \brief The flight editor, for QML
 *
 *  This class is what the dialog FlightLogEntryEditor.qml works with. The
 *  dialog hands a flight to edit(), or the data of a new flight to
 *  editNewFlight(). It shows the text properties in its fields and writes
 *  every change of a field back. The property result is the flight as it
 *  will be saved; the dialog shows it to the user while they type, and the
 *  page saves it. The properties errors and warnings say what is wrong with
 *  the content of the fields.
 *
 *  All dates and times are UTC. The class FlightEdit holds the rules: how
 *  the times are placed around the takeoff, what stays unchanged, and what
 *  counts as an error. This class adds what FlightEdit leaves to the app.
 *
 *  - The current time. The properties are computed again every minute,
 *    because a time that was in the future may no longer be.
 *
 *  - The maps. A coordinate that is missing in the result is looked up by
 *    the code of its airfield. The result is computed again when the maps
 *    change, for instance when they finish loading while the dialog is open.
 *
 *  - The texts of the errors and warnings.
 */
class FlightEditor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    /*! \brief Departure airfield: ICAO code or, for an airfield without code, its name */
    Q_PROPERTY(QString departure READ departure WRITE setDeparture NOTIFY departureChanged)

    /*! \brief Arrival airfield, as departure */
    Q_PROPERTY(QString arrival READ arrival WRITE setArrival NOTIFY arrivalChanged)

    /*! \brief Date of the takeoff, in yyyy-MM-dd format
     *
     *  The user sets the date with pickDate(). For a new flight, the date
     *  follows the takeoff time until then, see dateIsAutomatic.
     */
    Q_PROPERTY(QString date READ date NOTIFY dateChanged)

    /*! \brief Whether the date follows the takeoff time
     *
     *  This is the case for a new flight, until the user picks a date. The
     *  date is then set so that the takeoff is the most recent time that
     *  matches the takeoff field: today, or yesterday if today's takeoff
     *  would still be in the future.
     */
    Q_PROPERTY(bool dateIsAutomatic READ dateIsAutomatic NOTIFY dateIsAutomaticChanged)

    /*! \brief Off-block time: empty, or a time in HH:mm, H:mm, HHmm or Hmm format */
    Q_PROPERTY(QString offBlock READ offBlock WRITE setOffBlock NOTIFY offBlockChanged)

    /*! \brief Takeoff time, as offBlock. A flight cannot be saved without it. */
    Q_PROPERTY(QString takeoff READ takeoff WRITE setTakeoff NOTIFY takeoffChanged)

    /*! \brief Landing time, as offBlock */
    Q_PROPERTY(QString landing READ landing WRITE setLanding NOTIFY landingChanged)

    /*! \brief On-block time, as offBlock */
    Q_PROPERTY(QString onBlock READ onBlock WRITE setOnBlock NOTIFY onBlockChanged)

    /*! \brief Name of the pilot */
    Q_PROPERTY(QString pilot READ pilot WRITE setPilot NOTIFY pilotChanged)

    /*! \brief Callsign of the aircraft */
    Q_PROPERTY(QString callsign READ callsign WRITE setCallsign NOTIFY callsignChanged)

    /*! \brief Comments */
    Q_PROPERTY(QString comments READ comments WRITE setComments NOTIFY commentsChanged)

    /*! \brief Number of landings, from 1 to 99. An empty text means one. */
    Q_PROPERTY(QString landings READ landings WRITE setLandings NOTIFY landingsChanged)

    /*! \brief The flight as it will be saved
     *
     *  The flight that was given to edit(), with the content of the text
     *  properties applied. It has the identity of that flight.
     */
    Q_PROPERTY(Flightlog::Flight result READ result NOTIFY resultChanged)

    /*! \brief Problems that keep the flight from being saved
     *
     *  Translated texts, in the order of the fields.
     */
    Q_PROPERTY(QStringList errors READ errors NOTIFY resultChanged)

    /*! \brief Entries that can be saved, but are probably incomplete or mistyped
     *
     *  Translated texts, in the order of the fields.
     */
    Q_PROPERTY(QStringList warnings READ warnings NOTIFY resultChanged)

    /*! \brief True if the flight can be saved, that is, if there are no errors */
    Q_PROPERTY(bool acceptableInput READ acceptableInput NOTIFY resultChanged)

    /*! \brief True if the date is a calendar date */
    Q_PROPERTY(bool dateValid READ dateValid NOTIFY resultChanged)

    /*! \brief True if the number of landings is empty or a number from 1 to 99 */
    Q_PROPERTY(bool landingsAcceptable READ landingsAcceptable NOTIFY resultChanged)

    /*! \brief What the content of offBlock means */
    Q_PROPERTY(Flightlog::FlightEditTime offBlockTime READ offBlockTime NOTIFY resultChanged)

    /*! \brief What the content of takeoff means */
    Q_PROPERTY(Flightlog::FlightEditTime takeoffTime READ takeoffTime NOTIFY resultChanged)

    /*! \brief What the content of landing means */
    Q_PROPERTY(Flightlog::FlightEditTime landingTime READ landingTime NOTIFY resultChanged)

    /*! \brief What the content of onBlock means */
    Q_PROPERTY(Flightlog::FlightEditTime onBlockTime READ onBlockTime NOTIFY resultChanged)

public:
    /*! \brief Standard constructor
     *
     *  All text properties are empty.
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightEditor(QObject* parent = nullptr);

    // Default destructor
    ~FlightEditor() override = default;


    //
    // Getter Methods
    //

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property departure
     */
    [[nodiscard]] auto departure() const -> QString { return m_edit.text(FlightEdit::Departure); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property arrival
     */
    [[nodiscard]] auto arrival() const -> QString { return m_edit.text(FlightEdit::Arrival); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property date
     */
    [[nodiscard]] auto date() const -> QString { return m_edit.text(FlightEdit::Date); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property dateIsAutomatic
     */
    [[nodiscard]] auto dateIsAutomatic() const -> bool { return m_edit.dateIsAutomatic(); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property offBlock
     */
    [[nodiscard]] auto offBlock() const -> QString { return m_edit.text(FlightEdit::OffBlock); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property takeoff
     */
    [[nodiscard]] auto takeoff() const -> QString { return m_edit.text(FlightEdit::Takeoff); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landing
     */
    [[nodiscard]] auto landing() const -> QString { return m_edit.text(FlightEdit::Landing); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property onBlock
     */
    [[nodiscard]] auto onBlock() const -> QString { return m_edit.text(FlightEdit::OnBlock); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property pilot
     */
    [[nodiscard]] auto pilot() const -> QString { return m_edit.text(FlightEdit::Pilot); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property callsign
     */
    [[nodiscard]] auto callsign() const -> QString { return m_edit.text(FlightEdit::Callsign); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property comments
     */
    [[nodiscard]] auto comments() const -> QString { return m_edit.text(FlightEdit::Comments); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landings
     */
    [[nodiscard]] auto landings() const -> QString { return m_edit.text(FlightEdit::Landings); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property result
     */
    [[nodiscard]] auto result() const -> Flight { return m_result.flight; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property errors
     */
    [[nodiscard]] auto errors() const -> QStringList { return m_errors; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property warnings
     */
    [[nodiscard]] auto warnings() const -> QStringList { return m_warnings; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property acceptableInput
     */
    [[nodiscard]] auto acceptableInput() const -> bool { return m_result.errors.isEmpty(); }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property dateValid
     */
    [[nodiscard]] auto dateValid() const -> bool { return m_result.dateValid; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landingsAcceptable
     */
    [[nodiscard]] auto landingsAcceptable() const -> bool { return m_result.landingsAcceptable; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property offBlockTime
     */
    [[nodiscard]] auto offBlockTime() const -> FlightEditTime { return m_result.offBlock; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property takeoffTime
     */
    [[nodiscard]] auto takeoffTime() const -> FlightEditTime { return m_result.takeoff; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property landingTime
     */
    [[nodiscard]] auto landingTime() const -> FlightEditTime { return m_result.landing; }

    /*! \brief Getter function for property of the same name
     *
     *  @returns Property onBlockTime
     */
    [[nodiscard]] auto onBlockTime() const -> FlightEditTime { return m_result.onBlock; }


    //
    // Setter Methods
    //

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property departure
     */
    void setDeparture(const QString& text) { setText(FlightEdit::Departure, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property arrival
     */
    void setArrival(const QString& text) { setText(FlightEdit::Arrival, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property offBlock
     */
    void setOffBlock(const QString& text) { setText(FlightEdit::OffBlock, text); }

    /*! \brief Setter function for property of the same name
     *
     *  While dateIsAutomatic is true, a valid time also sets the date.
     *
     *  @param text Property takeoff
     */
    void setTakeoff(const QString& text) { setText(FlightEdit::Takeoff, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property landing
     */
    void setLanding(const QString& text) { setText(FlightEdit::Landing, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property onBlock
     */
    void setOnBlock(const QString& text) { setText(FlightEdit::OnBlock, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property pilot
     */
    void setPilot(const QString& text) { setText(FlightEdit::Pilot, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property callsign
     */
    void setCallsign(const QString& text) { setText(FlightEdit::Callsign, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property comments
     */
    void setComments(const QString& text) { setText(FlightEdit::Comments, text); }

    /*! \brief Setter function for property of the same name
     *
     *  @param text Property landings
     */
    void setLandings(const QString& text) { setText(FlightEdit::Landings, text); }


    //
    // Methods
    //

    /*! \brief Start to edit a flight
     *
     *  Sets the text properties from the flight. What the editor held
     *  before is discarded.
     *
     *  @param flight The flight to edit
     */
    Q_INVOKABLE void edit(const Flightlog::Flight& flight);

    /*! \brief Start to edit a new flight
     *
     *  The new flight has a new identity, one landing and no times. Its date
     *  is today, and dateIsAutomatic is true. What the editor held before is
     *  discarded.
     *
     *  @param departure Departure airfield, or empty
     *  @param arrival Arrival airfield, or empty
     *  @param callsign Callsign of the aircraft, or empty
     */
    Q_INVOKABLE void editNewFlight(const QString& departure, const QString& arrival, const QString& callsign);

    /*! \brief Set the date that the user picked
     *
     *  Sets the property date. The date no longer follows the takeoff time.
     *
     *  @param date Date in yyyy-MM-dd format
     */
    Q_INVOKABLE void pickDate(const QString& date);

    /*! \brief Check a time string, as entered by the user
     *
     *  @param time Time string
     *  @returns True if the string is a valid time of day in HH:mm, H:mm,
     *  HHmm or Hmm format
     */
    [[nodiscard]] Q_INVOKABLE static bool isValidTime(const QString& time);

    /*! \brief Bring a time string into the format HH:mm
     *
     *  The fields accept the time formats of isValidTime() while the user
     *  types, and show the time in one format once the input is finished.
     *
     *  @param time Time string
     *  @returns The time in HH:mm format if isValidTime() accepts @p time,
     *  and @p time unchanged otherwise
     */
    [[nodiscard]] Q_INVOKABLE static QString normalizedTime(const QString& time);

signals:
    /*! \brief Notifier signal */
    void departureChanged();

    /*! \brief Notifier signal */
    void arrivalChanged();

    /*! \brief Notifier signal */
    void dateChanged();

    /*! \brief Notifier signal */
    void dateIsAutomaticChanged();

    /*! \brief Notifier signal */
    void offBlockChanged();

    /*! \brief Notifier signal */
    void takeoffChanged();

    /*! \brief Notifier signal */
    void landingChanged();

    /*! \brief Notifier signal */
    void onBlockChanged();

    /*! \brief Notifier signal */
    void pilotChanged();

    /*! \brief Notifier signal */
    void callsignChanged();

    /*! \brief Notifier signal */
    void commentsChanged();

    /*! \brief Notifier signal */
    void landingsChanged();

    /*! \brief Notifier signal
     *
     *  Emitted when the properties that are computed from the texts may have
     *  changed: result, errors, warnings, acceptableInput, dateValid,
     *  landingsAcceptable and the four times.
     */
    void resultChanged();

private:
    Q_DISABLE_COPY_MOVE(FlightEditor)

    // Set the text of a field, emit the notifier signals and compute the
    // result again
    void setText(FlightEdit::Field field, const QString& text);

    // Emit the notifier signal of a text property
    void emitTextChanged(FlightEdit::Field field);

    // Compute the result, with its errors and warnings, from the texts
    void update();

    // Texts of the fields
    FlightEdit m_edit;

    // What the texts mean, with the coordinates looked up in the maps
    FlightEdit::Result m_result;

    // The errors and warnings of m_result, as translated texts
    QStringList m_errors;
    QStringList m_warnings;
};

} // namespace Flightlog
