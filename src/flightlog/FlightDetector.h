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

#include <QDateTime>
#include <QGeoCoordinate>
#include <QObject>
#include <QQmlEngine>

#include <functional>
#include <optional>

#include "units/Distance.h"
#include "units/Speed.h"

namespace Flightlog {

/*! \brief Abstract base class for automatic flight detection strategies
 *
 *  This class defines the interface for automatic takeoff and landing
 *  detection. Concrete subclasses implement detection logic appropriate
 *  for different types of flying (e.g. powered aircraft, paragliders).
 *
 *  The detection state machine has four states:
 *  - **Idle**: On the ground, monitoring for takeoff.
 *  - **TakeoffPhase**: Takeoff indicators detected, waiting for confirmation.
 *  - **InFlight**: Confirmed airborne, monitoring for landing.
 *  - **LandingPhase**: Landing indicators detected, waiting for confirmation.
 *
 *  Subclasses decide how to transition between these states based on
 *  position, speed, altitude, and other sensor data.
 *
 *  A detector takes everything it knows about the world from the Input of
 *  process(), from the arguments of endFlight() and from its AirfieldLookup.
 *  It does not read the clock, the position provider, the maps or the
 *  settings. The same sequence of calls therefore gives the same result, so
 *  that recorded or constructed flights can be replayed in tests, see
 *  tests/tst_AirplaneFlightDetector.cpp.
 */
class FlightDetector : public QObject
{
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_OBJECT

public:
    /*! \brief Detection state for automatic takeoff/landing detection
     *
     *  This enum is shared by all detector implementations.
     */
    enum DetectionState : quint8
    {
        Idle,          /*!< On ground, monitoring for takeoff */
        TakeoffPhase,  /*!< Takeoff indicators detected, waiting for confirmation */
        InFlight,      /*!< Confirmed airborne, monitoring for landing */
        LandingPhase   /*!< Landing indicators detected, waiting for confirmation */
    };
    Q_ENUM(DetectionState)

    /*! \brief One position fix, as a detector sees it */
    struct Input
    {
        /*! \brief Time of the fix */
        QDateTime timestamp;

        /*! \brief Position of the fix */
        QGeoCoordinate coordinate;

        /*! \brief Ground speed, not finite if unknown */
        Units::Speed groundSpeed;

        /*! \brief True altitude above mean sea level, not finite if unknown */
        Units::Distance altitudeAMSL;

        /*! \brief True altitude above the terrain
         *
         *  Not finite if unknown, for instance because there is no terrain
         *  data for the position.
         */
        Units::Distance altitudeAGL;

        /*! \brief Minimum speed of the aircraft
         *
         *  This is an airspeed, as configured for the aircraft. Not finite if
         *  the aircraft has none configured. A detector derives from it the
         *  ground speeds that it compares the fix with.
         */
        Units::Speed minimumSpeed;
    };

    /*! \brief An airfield, as a detector sees it */
    struct Airfield
    {
        /*! \brief Name that goes into the flight log, typically the ICAO code */
        QString name;

        /*! \brief Position of the airfield
         *
         *  The altitude is the elevation of the airfield. It is NaN if the
         *  elevation is unknown. A detector ignores such an airfield: no
         *  takeoff and no landing is detected there, and it does not give its
         *  name to a flight.
         */
        QGeoCoordinate coordinate;
    };

    /*! \brief Function that finds the airfield nearest to a position
     *
     *  The function returns the nearest airfield at any distance, or nothing
     *  if no airfield is known. The detector decides whether the airfield is
     *  close enough. A detector calls this function only when it needs the
     *  answer, because the lookup in the maps is expensive.
     */
    using AirfieldLookup = std::function<std::optional<Airfield>(const QGeoCoordinate& position)>;

    /*! \brief Standard constructor
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightDetector(QObject* parent = nullptr) : QObject(parent) {}

    /*! \brief Standard destructor */
    ~FlightDetector() override = default;

    /*! \brief Current detection state
     *
     *  @returns The current detection state
     */
    [[nodiscard]] virtual auto detectionState() const -> DetectionState = 0;

    /*! \brief Process a position fix
     *
     *  Called on every position update when auto-detection is enabled.
     *  Subclasses implement the state machine transitions here.
     *
     *  An input without valid timestamp or without valid coordinate is
     *  ignored.
     *
     *  @param input The position fix
     */
    virtual void process(const Input& input) = 0;

    /*! \brief Manually end the current in-flight recording
     *
     *  If the detector is in the InFlight or LandingPhase state, this
     *  reports a landing at the given time and position, and resolves the
     *  nearest airfield if the position is valid and an airfield is close.
     *  The accumulated landing count from LandingPhase is preserved. Resets
     *  the detection state to Idle.
     *
     *  Does nothing if the detection state is Idle or TakeoffPhase.
     *
     *  @param time The landing time
     *  @param position The landing position, may be invalid if unknown
     */
    virtual void endFlight(const QDateTime& time, const QGeoCoordinate& position) = 0;

    /*! \brief Reset the detection state to Idle
     *
     *  Clears all pending detection data and returns to the Idle state.
     *  Used when auto-detection is disabled while detection is in progress.
     */
    virtual void resetDetection() = 0;

    /*! \brief Number of landings counted so far in the flight in progress
     *
     *  These are the touch-and-goes of the flight. The landing that ends the
     *  flight is not included; landingDetected() reports the total.
     *
     *  @returns The number of landings, 0 if no flight is in progress
     */
    [[nodiscard]] virtual int landingCount() const = 0;

    /*! \brief Resume a flight that was in progress when the app ended
     *
     *  Puts an idle detector into the InFlight state, as if it had detected
     *  the takeoff of the flight itself. It emits detectionStateChanged(),
     *  but not takeoffDetected(): the takeoff has been reported before the
     *  app ended. From then on, the detector ends the flight by its usual
     *  rules.
     *
     *  Does nothing unless the detection state is Idle and the start time is
     *  valid.
     *
     *  @param startTime The takeoff time of the flight
     *  @param landingCount The landings counted so far, see landingCount()
     */
    virtual void resumeFlight(const QDateTime& startTime, int landingCount) = 0;

signals:
    /*! \brief Emitted when the detection state changes
     *
     *  When a takeoff or a landing changes the state, takeoffDetected() or
     *  landingDetected() is emitted first. Whoever reacts to the state then
     *  finds the takeoff or landing already reported. detectionState()
     *  returns the new state during all of these signals.
     */
    void detectionStateChanged();

    /*! \brief Emitted when a takeoff is confirmed
     *
     *  @param departureICAO ICAO code of the departure airport (may be empty)
     *  @param departureCoordinate Coordinate of the departure airport
     *  @param startTime The takeoff time
     */
    void takeoffDetected(const QString& departureICAO,
                         const QGeoCoordinate& departureCoordinate,
                         const QDateTime& startTime);

    /*! \brief Emitted when a landing is confirmed
     *
     *  Emitted when the flight ends: on the LandingPhase → Idle transition,
     *  after the aircraft has come to a full stop, and when the flight is
     *  ended in any other way. A touch-and-go does not end the flight and
     *  does not emit this signal; it adds to the landing count.
     *
     *  @param arrivalICAO ICAO code of the arrival airport (may be empty)
     *  @param arrivalCoordinate Coordinate of the arrival airport
     *  @param landingTime The landing time
     *  @param landingCount Number of landings (1 for normal, >1 for touch-and-go)
     */
    void landingDetected(const QString& arrivalICAO,
                         const QGeoCoordinate& arrivalCoordinate,
                         const QDateTime& landingTime,
                         int landingCount);

private:
    Q_DISABLE_COPY_MOVE(FlightDetector)
};

} // namespace Flightlog
