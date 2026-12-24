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

/*! \brief Automatic detection of takeoff and landing, for powered aircraft
 *
 *  This class implements a state machine suitable for powered aircraft
 *  (airplanes, motor gliders, etc.). It uses ground speed, altitude AGL,
 *  and proximity to ICAO airfields to detect takeoff and landing. The state
 *  machine has four states:
 *  - **Idle**: On the ground, monitoring for takeoff.
 *  - **TakeoffPhase**: Takeoff indicators detected, waiting for confirmation.
 *  - **InFlight**: Confirmed airborne, monitoring for landing.
 *  - **LandingPhase**: Landing indicators detected, waiting for confirmation.
 *
 *  The detector takes everything it knows about the world from the Input of
 *  process(), from the arguments of endFlight() and from its AirfieldLookup.
 *  It does not read the clock, the position provider, the maps or the
 *  settings. The same sequence of calls therefore gives the same result, so
 *  that recorded or constructed flights can be replayed in tests, see
 *  tests/tst_FlightDetector.cpp.
 *
 *  The detector compares the ground speed with two speeds that it derives
 *  from the minimum speed of the aircraft, Input::minimumSpeed.
 *
 *  - The **moving speed** is half the minimum speed. At or above it, the
 *    aircraft is taken to be in its takeoff roll or flying; below it, to be
 *    standing or taxiing. The minimum speed is an airspeed, and the ground
 *    speed is lower by the headwind, which the detector does not know. With
 *    the factor one half, a takeoff into a headwind of up to half the
 *    minimum speed, and more for an aircraft that climbs faster than its
 *    minimum speed, is still detected.
 *  - The **touchdown speed** is the minimum speed. A ground speed below it
 *    during the landing phase is taken as evidence that the aircraft has
 *    touched down. It is not lowered: at half the minimum speed, hardly any
 *    roll of a touch-and-go would count.
 *
 *  For an aircraft without minimum speed, both are 50 km/h.
 *
 *  Detection criteria:
 *
 *  - **Takeoff**: Ground speed reaches the moving speed within 5 km of an
 *    airfield, confirmed by altitude gain of at least 200 ft above airfield
 *    elevation within 60 seconds. Where terrain elevation data is available,
 *    the confirmation also needs 200 ft above the terrain directly
 *    underneath, so that a car on a road above the airfield is not taken for
 *    an aircraft.
 *  - **Landing (near a charted airfield)**: Altitude below 100 ft above
 *    airfield elevation within 5 km of an airfield starts the landing phase.
 *    The landing is confirmed, and the flight ends, when the aircraft has
 *    then been below the moving speed for 60 seconds. The landing
 *    time is the start of the landing phase.
 *  - **Landing (anywhere, e.g. an outlanding)**: Ground speed below the
 *    moving speed, sustained for 60 seconds, while
 *    below 100 ft above the terrain directly underneath (from elevation
 *    data, not tied to any airfield). This is what lets an outlanding away
 *    from any charted airfield still be detected automatically and
 *    promptly. The landing time is the start of these 60 seconds, the
 *    landing position is the position at their end.
 *    The altitude gate matters: ground speed alone can read near
 *    zero while still fully airborne — e.g. a glider circling in a strong
 *    headwind — so low speed is only trusted close to the ground.
 *  - **Touch-and-go, go-around**: While in LandingPhase, altitude gain >
 *    200 ft above airfield elevation, or leaving the 5 km around the
 *    airfield, continues the same flight. Pattern work therefore gives one
 *    flight with several landings. A short slow stretch during the roll does
 *    not end the flight. The landing count goes up by one only if the ground
 *    speed was below the touchdown speed at some fix of the landing phase,
 *    which is taken as evidence of a touchdown. A go-around or a low pass is
 *    not counted. A touch-and-go whose roll stays above the touchdown speed
 *    is not counted either, because it cannot be told from a go-around.
 *  - **Abort**: Speed drops below half the moving speed or 60 seconds
 *    elapse in TakeoffPhase without altitude confirmation.
 */
class FlightDetector : public QObject
{
    QML_ELEMENT
    QML_UNCREATABLE("")
    Q_OBJECT

public:
    /*! \brief Detection state for automatic takeoff/landing detection */
    enum DetectionState : quint8
    {
        Idle,          /*!< On ground, monitoring for takeoff */
        TakeoffPhase,  /*!< Takeoff indicators detected, waiting for confirmation */
        InFlight,      /*!< Confirmed airborne, monitoring for landing */
        LandingPhase   /*!< Landing indicators detected, waiting for confirmation */
    };
    Q_ENUM(DetectionState)

    /*! \brief One position fix, as the detector sees it */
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
         *  the aircraft has none configured. The detector derives from it the
         *  ground speeds that it compares the fix with.
         */
        Units::Speed minimumSpeed;
    };

    /*! \brief An airfield, as the detector sees it */
    struct Airfield
    {
        /*! \brief Name that goes into the flight log, typically the ICAO code */
        QString name;

        /*! \brief Position of the airfield
         *
         *  The altitude is the elevation of the airfield. It is NaN if the
         *  elevation is unknown. The detector ignores such an airfield: no
         *  takeoff and no landing is detected there, and it does not give its
         *  name to a flight.
         */
        QGeoCoordinate coordinate;
    };

    /*! \brief Function that finds the airfield nearest to a position
     *
     *  The function returns the nearest airfield at any distance, or nothing
     *  if no airfield is known. The detector decides whether the airfield is
     *  close enough. The detector calls this function only when it needs the
     *  answer, because the lookup in the maps is expensive.
     */
    using AirfieldLookup = std::function<std::optional<Airfield>(const QGeoCoordinate& position)>;

    /*! \brief Standard constructor
     *
     *  @param airfieldLookup Function that finds the airfield nearest to a
     *  position
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightDetector(AirfieldLookup airfieldLookup, QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~FlightDetector() override = default;

    /*! \brief Current detection state
     *
     *  @returns The current detection state
     */
    [[nodiscard]] auto detectionState() const -> DetectionState { return m_detectionState; }

    /*! \brief Process a position fix
     *
     *  Called on every position update when auto-detection is enabled. This
     *  is where the state machine moves from one state to the next.
     *
     *  An input without valid timestamp or without valid coordinate is
     *  ignored.
     *
     *  @param input The position fix
     */
    void process(const Input& input);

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
    void endFlight(const QDateTime& time, const QGeoCoordinate& position);

    /*! \brief Reset the detection state to Idle
     *
     *  Clears all pending detection data and returns to the Idle state.
     *  Used when auto-detection is disabled while detection is in progress.
     */
    void resetDetection();

    /*! \brief Number of landings counted so far in the flight in progress
     *
     *  These are the touch-and-goes of the flight. The landing that ends the
     *  flight is not included; landingDetected() reports the total.
     *
     *  @returns The number of landings, 0 if no flight is in progress
     */
    [[nodiscard]] auto landingCount() const -> int { return m_landingCount; }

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
    void resumeFlight(const QDateTime& startTime, int landingCount);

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

    // The airfield nearest to the position, if it is closer than
    // airfieldProximityM and has an elevation
    [[nodiscard]] auto airfieldNear(const QGeoCoordinate& position) const -> std::optional<Airfield>;

    AirfieldLookup m_airfieldLookup;

    DetectionState m_detectionState {Idle};

    // Pending data accumulated during TakeoffPhase / InFlight / LandingPhase
    QString m_pendingDepartureICAO;
    QGeoCoordinate m_pendingDepartureCoordinate;
    QDateTime m_pendingStartTime;
    Units::Distance m_pendingDepartureElevation;

    // Pending data accumulated during LandingPhase
    QDateTime m_landingPhaseEntryTime;
    int m_landingCount {0};

    // True if a fix of the current landing phase had a ground speed below
    // the touchdown speed: evidence of a touchdown
    bool m_slowInLandingPhase {false};

    // When sustained low ground speed was first observed. During InFlight,
    // low ground speed near the ground (terrain AGL), for outlanding
    // detection away from any airfield. During LandingPhase, ground speed
    // that is low or unknown, for the full stop. Invalid whenever that
    // condition isn't currently met.
    QDateTime m_lowSpeedEntryTime;

    // Detection thresholds
    static constexpr double airfieldProximityM = 5000.0;        ///< Maximum distance to an airfield for detection
    static constexpr double altitudeGainFT = 200.0;             ///< Minimum altitude above airfield elevation (and above the terrain, where known) to confirm takeoff
    static constexpr double landingAltitudeAGLFT = 100.0;       ///< Maximum altitude above airfield elevation (or terrain, for the airfield-independent outlanding check) to detect landing
    static constexpr double maxTakeoffAltitudeAGLFT = 500.0;    ///< Maximum altitude above airfield to consider a takeoff
    static constexpr double movingSpeedFactor = 0.5;            ///< Moving speed, as a fraction of the minimum speed of the aircraft
    static constexpr double defaultSpeedKMH = 50.0;             ///< Moving speed and touchdown speed for an aircraft without minimum speed
    static constexpr double takeoffAbortSpeedFactor = 0.5;      ///< Abort takeoff detection below this fraction of the moving speed
    static constexpr double maxFlightDurationH = 18.0;          ///< Last-resort auto-end after this many hours InFlight, for when even the outlanding check can't confirm a landing (e.g. no terrain data for the region)
    static constexpr qint64 takeoffConfirmTimeoutS = 60;        ///< Abort takeoff detection if no altitude gain after this many seconds
    static constexpr qint64 landingConfirmTimeoutS = 60;        ///< Confirm landing (near an airfield, or the airfield-independent outlanding check) if speed stays low for this many seconds

    // Helpers
    void clearPendingState();   ///< Reset all pending members to defaults; does not change state or emit signals
};

} // namespace Flightlog
