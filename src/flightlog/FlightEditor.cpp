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

#include "GlobalObject.h"
#include "flightlog/FlightEditor.h"
#include "flightlog/FlightLog.h"
#include "geomaps/GeoMapProvider.h"
#include "navigation/Clock.h"


Flightlog::FlightEditor::FlightEditor(QObject* parent)
    : QObject(parent)
{
    // The maps can finish loading or change while the user edits, and with
    // them the coordinates of the airfields
    if (auto* geoMapProvider = GlobalObject::geoMapProvider(); geoMapProvider != nullptr) {
        connect(geoMapProvider, &GeoMaps::GeoMapProvider::waypointsChanged, this, &FlightEditor::update);
    }
    // A time that was in the future may no longer be. The clock notifies
    // once a minute.
    if (auto* clock = GlobalObject::clock(); clock != nullptr) {
        connect(clock, &Navigation::Clock::timeChanged, this, &FlightEditor::update);
    }
    update();
}


void Flightlog::FlightEditor::edit(const Flightlog::Flight& flight)
{
    const auto wasAutomatic = m_edit.dateIsAutomatic();
    const auto previous = m_edit;
    m_edit = FlightEdit(flight, QDateTime::currentDateTimeUtc());

    for (const auto field : {FlightEdit::Departure, FlightEdit::Arrival, FlightEdit::Date, FlightEdit::OffBlock, FlightEdit::Takeoff, FlightEdit::Landing,
                             FlightEdit::OnBlock, FlightEdit::Pilot, FlightEdit::Callsign, FlightEdit::Comments, FlightEdit::Landings}) {
        if (m_edit.text(field) != previous.text(field)) {
            emitTextChanged(field);
        }
    }
    if (m_edit.dateIsAutomatic() != wasAutomatic) {
        emit dateIsAutomaticChanged();
    }
    update();
}


void Flightlog::FlightEditor::editNewFlight(const QString& departure, const QString& arrival, const QString& callsign)
{
    edit(FlightEdit::newFlight(departure, arrival, callsign));
}


void Flightlog::FlightEditor::pickDate(const QString& date)
{
    const auto wasAutomatic = m_edit.dateIsAutomatic();
    const auto previous = m_edit.text(FlightEdit::Date);
    m_edit.pickDate(date);

    if (m_edit.text(FlightEdit::Date) != previous) {
        emit dateChanged();
    }
    if (wasAutomatic) {
        emit dateIsAutomaticChanged();
    }
    update();
}


auto Flightlog::FlightEditor::isValidTime(const QString& time) -> bool
{
    return FlightEdit::isValidTime(time);
}


auto Flightlog::FlightEditor::normalizedTime(const QString& time) -> QString
{
    return FlightEdit::normalizedTime(time);
}


void Flightlog::FlightEditor::setText(FlightEdit::Field field, const QString& text)
{
    if (m_edit.text(field) == text) {
        return;
    }
    const auto previousDate = m_edit.text(FlightEdit::Date);
    m_edit.setText(field, text, QDateTime::currentDateTimeUtc());

    emitTextChanged(field);
    // The date may have followed the takeoff time
    if (m_edit.text(FlightEdit::Date) != previousDate) {
        emit dateChanged();
    }
    update();
}


void Flightlog::FlightEditor::emitTextChanged(FlightEdit::Field field)
{
    switch (field) {
    case FlightEdit::Departure:
        emit departureChanged();
        break;
    case FlightEdit::Arrival:
        emit arrivalChanged();
        break;
    case FlightEdit::Date:
        emit dateChanged();
        break;
    case FlightEdit::OffBlock:
        emit offBlockChanged();
        break;
    case FlightEdit::Takeoff:
        emit takeoffChanged();
        break;
    case FlightEdit::Landing:
        emit landingChanged();
        break;
    case FlightEdit::OnBlock:
        emit onBlockChanged();
        break;
    case FlightEdit::Pilot:
        emit pilotChanged();
        break;
    case FlightEdit::Callsign:
        emit callsignChanged();
        break;
    case FlightEdit::Comments:
        emit commentsChanged();
        break;
    case FlightEdit::Landings:
        emit landingsChanged();
        break;
    }
}


void Flightlog::FlightEditor::update()
{
    m_result = m_edit.result(QDateTime::currentDateTimeUtc());
    FlightLog::resolveCoordinates(m_result.flight);

    m_errors.clear();
    for (const auto error : std::as_const(m_result.errors)) {
        switch (error) {
        case FlightEdit::Error::InvalidDate:
            m_errors << tr("Invalid takeoff date");
            break;
        case FlightEdit::Error::InvalidOffBlockTime:
            m_errors << tr("Invalid off-block time");
            break;
        case FlightEdit::Error::NoTakeoffTime:
            m_errors << tr("No takeoff time");
            break;
        case FlightEdit::Error::InvalidTakeoffTime:
            m_errors << tr("Invalid takeoff time");
            break;
        case FlightEdit::Error::InvalidLandingTime:
            m_errors << tr("Invalid landing time");
            break;
        case FlightEdit::Error::InvalidOnBlockTime:
            m_errors << tr("Invalid on-block time");
            break;
        case FlightEdit::Error::OffBlockTimeInFuture:
            m_errors << tr("Off-block time in the future");
            break;
        case FlightEdit::Error::TakeoffTimeInFuture:
            m_errors << tr("Takeoff time in the future");
            break;
        case FlightEdit::Error::LandingTimeInFuture:
            m_errors << tr("Landing time in the future");
            break;
        case FlightEdit::Error::OnBlockTimeInFuture:
            m_errors << tr("On-block time in the future");
            break;
        case FlightEdit::Error::InvalidLandingCount:
            m_errors << tr("Invalid number of landings");
            break;
        }
    }

    m_warnings.clear();
    for (const auto warning : std::as_const(m_result.warnings)) {
        switch (warning) {
        case FlightEdit::Warning::NoDeparture:
            m_warnings << tr("No departure location");
            break;
        case FlightEdit::Warning::NoArrival:
            m_warnings << tr("No arrival location");
            break;
        case FlightEdit::Warning::OffBlockAfterTakeoff:
            m_warnings << tr("Off-block time after takeoff");
            break;
        case FlightEdit::Warning::LongTaxiOut:
            m_warnings << tr("More than 1 h between off-block and takeoff");
            break;
        case FlightEdit::Warning::LandingBeforeTakeoff:
            m_warnings << tr("Landing before takeoff");
            break;
        case FlightEdit::Warning::LongFlight:
            m_warnings << tr("Flight time more than 12 h");
            break;
        case FlightEdit::Warning::OnBlockBeforeLanding:
            m_warnings << tr("On-block time before landing");
            break;
        case FlightEdit::Warning::LongTaxiIn:
            m_warnings << tr("More than 1 h between landing and on-block");
            break;
        case FlightEdit::Warning::OnBlockBeforeTakeoff:
            m_warnings << tr("On-block time before takeoff");
            break;
        }
    }

    emit resultChanged();
}
