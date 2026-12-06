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

#include "flightlog/FlightDetector.h"

using namespace Qt::Literals::StringLiterals;

namespace Flightlog {

/*! \brief Flight detection for powered aircraft
 *
 *  This detector implements a state machine suitable for powered aircraft
 *  (airplanes, motor gliders, etc.). It uses ground speed, altitude AGL,
 *  and proximity to ICAO airfields to detect takeoff and landing.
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
class AirplaneFlightDetector : public FlightDetector
{
    Q_OBJECT

public:
    /*! \brief Standard constructor
     *
     *  @param airfieldLookup Function that finds the airfield nearest to a
     *  position
     *  @param parent The standard QObject parent pointer
     */
    explicit AirplaneFlightDetector(AirfieldLookup airfieldLookup, QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~AirplaneFlightDetector() override = default;

    [[nodiscard]] auto detectionState() const -> DetectionState override { return m_detectionState; }

    void process(const Input& input) override;

    void endFlight(const QDateTime& time, const QGeoCoordinate& position) override;

    void resetDetection() override;

    [[nodiscard]] auto landingCount() const -> int override { return m_landingCount; }

    void resumeFlight(const QDateTime& startTime, int landingCount) override;

private:
    Q_DISABLE_COPY_MOVE(AirplaneFlightDetector)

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
