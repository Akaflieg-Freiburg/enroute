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

#include <QTest>
#include <QTimeZone>

#include <cmath>
#include <limits>
#include <tuple>

#include "flightlog/AirplaneFlightDetector.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::AirplaneFlightDetector;
using Flightlog::FlightDetector;

/* Tests for AirplaneFlightDetector
 *
 * Every test feeds a constructed sequence of position fixes into a detector
 * and looks at the states and at the takeoffs and landings that it reports.
 *
 * A test for a known defect states the behaviour that is wanted and is marked
 * with QEXPECT_FAIL and the number of the finding in FlightLog-review.md. Such
 * a test is reported as XFAIL as long as the defect exists. When the defect
 * is fixed, the test is reported as XPASS, which counts as a failure: remove
 * the QEXPECT_FAIL line then. At present there is no such test.
 */

namespace {

constexpr double NaN = std::numeric_limits<double>::quiet_NaN();

// Two airfields, 39 km apart
const FlightDetector::Airfield EDTF {u"EDTF"_s, {48.0227, 7.8327, 244.0}};
const FlightDetector::Airfield EDTL {u"EDTL"_s, {48.3693, 7.8277, 156.0}};

// Time of a fix, in seconds after the start of the scenario
QDateTime at(int seconds)
{
    return QDateTime(QDate(2026, 6, 1), QTime(10, 0), QTimeZone::UTC).addSecs(seconds);
}

struct Takeoff
{
    QString airfield;
    QGeoCoordinate coordinate;
    QDateTime time;
};

struct Landing
{
    QString airfield;
    QGeoCoordinate coordinate;
    QDateTime time;
    int landingCount {0};
};

// A detector, the world around it, and what it has reported
class Scenario
{
public:
    explicit Scenario(const QList<FlightDetector::Airfield>& airfields = {EDTF, EDTL})
        : detector([airfields](const QGeoCoordinate& position) -> std::optional<FlightDetector::Airfield> {
            std::optional<FlightDetector::Airfield> nearest;
            for (const auto& airfield : airfields) {
                if (!nearest.has_value() || (position.distanceTo(airfield.coordinate) < position.distanceTo(nearest->coordinate))) {
                    nearest = airfield;
                }
            }
            return nearest;
        })
    {
        QObject::connect(&detector, &FlightDetector::takeoffDetected, &detector,
                         [this](const QString& airfield, const QGeoCoordinate& coordinate, const QDateTime& time) {
                             takeoffs.append({airfield, coordinate, time});
                             stateAtSignal.append(detector.detectionState());
                             signalOrder.append(u"takeoff"_s);
                         });
        QObject::connect(&detector, &FlightDetector::landingDetected, &detector,
                         [this](const QString& airfield, const QGeoCoordinate& coordinate, const QDateTime& time, int landingCount) {
                             landings.append({airfield, coordinate, time, landingCount});
                             stateAtSignal.append(detector.detectionState());
                             signalOrder.append(u"landing"_s);
                         });
        QObject::connect(&detector, &FlightDetector::detectionStateChanged, &detector,
                         [this]() {
                             stateAtSignal.append(detector.detectionState());
                             signalOrder.append(u"state"_s);
                         });
    }

    // Fixes are given relative to this place: 'distanceM' is measured from
    // here to the north, and heights are measured from its elevation.
    void moveTo(const FlightDetector::Airfield& airfield)
    {
        origin = airfield.coordinate;
    }

    // Feed one fix into the detector.
    //
    // seconds    time, see at()
    // speedKN    ground speed, NaN if unknown
    // heightFT   height above the elevation of the origin, NaN if unknown
    // distanceM  distance from the origin, to the north
    FlightDetector::Input fix(int seconds, double speedKN, double heightFT, double distanceM = 0.0)
    {
        FlightDetector::Input input;
        input.timestamp = at(seconds);
        input.coordinate = origin.atDistanceAndAzimuth(distanceM, 0.0);
        input.minimumSpeed = minimumSpeed;
        if (std::isfinite(speedKN)) {
            input.groundSpeed = Units::Speed::fromKN(speedKN);
        }
        if (std::isfinite(heightFT)) {
            input.altitudeAMSL = Units::Distance::fromM(origin.altitude()) + Units::Distance::fromFT(heightFT);
            input.coordinate.setAltitude(input.altitudeAMSL.toM());
            if (std::isfinite(terrainHeightFT)) {
                input.altitudeAGL = Units::Distance::fromFT(qMax(heightFT - terrainHeightFT, 0.0));
            }
        }
        detector.process(input);
        return input;
    }

    // Taxi, takeoff roll and climb at the origin. Ends 250 ft above the
    // origin, 30 s after 'seconds'.
    void takeOff(int seconds = 0)
    {
        fix(seconds, 5, 0);
        fix(seconds + 10, 40, 0, 100);
        fix(seconds + 20, 60, 100, 400);
        fix(seconds + 30, 70, 250, 800);
    }

    // Roll out at the origin and stand still. The aircraft is slow from
    // 'seconds' on, and the last fix, 60 s later, confirms the landing.
    FlightDetector::Input fullStop(int seconds)
    {
        fix(seconds, 20, 0);
        fix(seconds + 30, 5, 0);
        return fix(seconds + 60, 0, 0);
    }

    [[nodiscard]] auto state() const { return detector.detectionState(); }

    // The world. Change these before feeding fixes.
    Units::Speed minimumSpeed {};                           // minimum speed of the aircraft; not finite: none, the detector then compares with 50 km/h (27 kn)
    double terrainHeightFT {0.0};                           // height of the terrain above the elevation of the origin; NaN: no terrain data
    QGeoCoordinate origin {EDTF.coordinate};

    AirplaneFlightDetector detector;
    QList<Takeoff> takeoffs;
    QList<Landing> landings;

    // The signals of the detector in the order of their emission, as
    // "takeoff", "landing" and "state", and the state of the detector at
    // each of them
    QStringList signalOrder;
    QList<FlightDetector::DetectionState> stateAtSignal;
};

} // namespace


class tst_AirplaneFlightDetector : public QObject
{
    Q_OBJECT

private slots:
    // Behaviour that is in order
    void flightBetweenAirfields();
    void takeoffAbortedBySpeed();
    void takeoffAbortedByTimeout();
    void noTakeoffAwayFromAirfields();
    void noTakeoffHighAboveAirfield();
    void noTakeoffOnRoadAboveAirfield();
    void takeoffOverRisingTerrain();
    void takeoffWithoutTerrainData();
    void noTakeoffWithoutGroundSpeed();
    void invalidInputIsIgnored();
    void outlanding();
    void outlandingTimeRestartsAfterInterruption();
    void noOutlandingWithoutTerrainData();
    void noOutlandingHighAboveGround();
    void flightEndsAfterEighteenHours();
    void endFlight();
    void endFlightWithoutPosition();
    void endFlightOnGroundDoesNothing();
    void resetDetection();
    void fullStopNeedsSixtySeconds();
    void touchAndGoIsOneFlight();
    void stopAndGo();
    void lowAndFastDoesNotEndFlight();
    void leavingAirfieldLowAndFast();
    void landingWithoutGroundSpeed();
    void goAroundIsNotALanding();
    void speedsOfAircraftWithMinimumSpeed();
    void takeoffIntoHeadwind();
    void stopAndGoIntoHeadwind();
    void touchdownEvidenceUsesMinimumSpeed();
    void outlandingUsesMovingSpeed();
    void airfieldWithoutElevationIsIgnored();
    void takeoffAndLandingAreReportedBeforeStateChange();
    void landingCountOfFlightInProgress();
    void resumeFlight();

private:
    // Helper of touchAndGoIsOneFlight
    static QList<int> landingCountsOfPattern(const QList<std::tuple<int, double, double>>& touchAndGo, Units::Speed minimumSpeed = {});
};


void tst_AirplaneFlightDetector::flightBetweenAirfields()
{
    Scenario s;

    s.fix(0, 5, 0); // taxi
    QCOMPARE(s.state(), FlightDetector::Idle);
    const auto roll = s.fix(10, 40, 0, 100); // faster than the takeoff speed
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(20, 60, 100, 400);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    QVERIFY(s.takeoffs.isEmpty());
    s.fix(30, 70, 250, 800); // more than 200 ft above the airfield
    QCOMPARE(s.state(), FlightDetector::InFlight);

    // The takeoff is the fix that started the takeoff phase, not the airfield
    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.takeoffs[0].airfield, u"EDTF"_s);
    QCOMPARE(s.takeoffs[0].time, at(10));
    QCOMPARE(s.takeoffs[0].coordinate, roll.coordinate);

    s.fix(600, 100, 3000, 15000); // cruise
    QCOMPARE(s.state(), FlightDetector::InFlight);

    s.moveTo(EDTL);
    s.fix(1800, 70, 500, 3000); // near the airfield, but high
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(1830, 65, 80, 500); // less than 100 ft above the airfield
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(1840, 60, 10, 100);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    QVERIFY(s.landings.isEmpty());
    s.fix(1850, 20, 0); // slower than the takeoff speed
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    QVERIFY(s.landings.isEmpty());
    const auto stop = s.fix(1910, 0, 0, 50); // slow for 60 s
    QCOMPARE(s.state(), FlightDetector::Idle);

    // The landing time is the start of the landing phase, the landing
    // position is where the aircraft stands at the confirmation
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].airfield, u"EDTL"_s);
    QCOMPARE(s.landings[0].time, at(1830));
    QCOMPARE(s.landings[0].coordinate, stop.coordinate);
    QCOMPARE(s.landings[0].landingCount, 1);
    QCOMPARE(s.takeoffs.size(), 1);
}


void tst_AirplaneFlightDetector::takeoffAbortedBySpeed()
{
    Scenario s;
    s.fix(0, 40, 0);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(5, 20, 0, 100); // slower, but not below half the takeoff speed
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(10, 10, 0, 150);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QVERIFY(s.takeoffs.isEmpty());
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::takeoffAbortedByTimeout()
{
    Scenario s;
    s.fix(0, 40, 0);
    s.fix(60, 40, 0, 1200); // fast, but on the ground
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(61, 40, 0, 1220);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QVERIFY(s.takeoffs.isEmpty());
}


void tst_AirplaneFlightDetector::noTakeoffAwayFromAirfields()
{
    Scenario s;
    s.fix(0, 60, 0, 6000); // more than 5 km from the airfield
    s.fix(10, 60, 300, 6300);
    QCOMPARE(s.state(), FlightDetector::Idle);

    Scenario noAirfields(QList<FlightDetector::Airfield> {});
    noAirfields.fix(0, 60, 0);
    noAirfields.fix(10, 60, 300, 300);
    QCOMPARE(noAirfields.state(), FlightDetector::Idle);
}


void tst_AirplaneFlightDetector::noTakeoffHighAboveAirfield()
{
    Scenario s;
    s.fix(0, 100, 600); // more than 500 ft above the airfield
    s.fix(10, 100, 600, 500);
    QCOMPARE(s.state(), FlightDetector::Idle);
}


void tst_AirplaneFlightDetector::noTakeoffOnRoadAboveAirfield()
{
    // A car at 60 km/h, 2 km from the airfield, on a road that lies 300 ft
    // above the airfield. It is high above the airfield, but not above the
    // ground.
    Scenario s;
    s.terrainHeightFT = 300;
    for (int t = 0; t < 120; t += 5) {
        s.fix(t, 32, 300, 2000 + 17 * t);
        QVERIFY(s.state() != FlightDetector::InFlight);
    }
    QVERIFY(s.takeoffs.isEmpty());
}


void tst_AirplaneFlightDetector::takeoffOverRisingTerrain()
{
    Scenario s;
    s.fix(0, 5, 0);
    const auto roll = s.fix(10, 40, 0, 100);
    s.fix(20, 60, 100, 400);

    // The terrain under the climb-out lies 150 ft above the airfield
    s.terrainHeightFT = 150;
    s.fix(30, 70, 250, 800); // 250 ft above the airfield, 100 ft above ground
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    QVERIFY(s.takeoffs.isEmpty());
    s.fix(40, 70, 400, 1200); // 250 ft above ground
    QCOMPARE(s.state(), FlightDetector::InFlight);

    // The later confirmation does not move the takeoff
    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.takeoffs[0].time, at(10));
    QCOMPARE(s.takeoffs[0].coordinate, roll.coordinate);
}


void tst_AirplaneFlightDetector::takeoffWithoutTerrainData()
{
    // Without terrain data, the height above the airfield confirms the takeoff
    Scenario s;
    s.terrainHeightFT = NaN;
    s.takeOff();
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.takeoffs[0].time, at(10));
}


void tst_AirplaneFlightDetector::noTakeoffWithoutGroundSpeed()
{
    Scenario s;
    s.fix(0, NaN, 0);
    s.fix(10, NaN, 300, 300);
    QCOMPARE(s.state(), FlightDetector::Idle);
}


void tst_AirplaneFlightDetector::invalidInputIsIgnored()
{
    Scenario s;
    FlightDetector::Input input;
    input.timestamp = at(0);
    input.coordinate = EDTF.coordinate;
    input.groundSpeed = Units::Speed::fromKN(40);
    input.altitudeAMSL = Units::Distance::fromM(244);

    auto noTime = input;
    noTime.timestamp = {};
    s.detector.process(noTime);
    QCOMPARE(s.state(), FlightDetector::Idle);

    auto noCoordinate = input;
    noCoordinate.coordinate = {};
    s.detector.process(noCoordinate);
    QCOMPARE(s.state(), FlightDetector::Idle);

    // The complete input does start the takeoff phase. The aircraft has no
    // minimum speed, which is in order.
    s.detector.process(input);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
}


void tst_AirplaneFlightDetector::outlanding()
{
    Scenario s;
    s.takeOff();
    s.fix(600, 60, 500, 20000); // far from both airfields
    s.fix(700, 10, 20, 20500);  // slow and low
    s.fix(730, 0, 0, 20600);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    const auto last = s.fix(760, 0, 0, 20600); // slow and low for 60 s
    QCOMPARE(s.state(), FlightDetector::Idle);

    // The landing time is the first fix that was slow and low, the landing
    // position is where the aircraft stands at the confirmation
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].airfield, QString());
    QCOMPARE(s.landings[0].time, at(700));
    QCOMPARE(s.landings[0].coordinate, last.coordinate);
    QCOMPARE(s.landings[0].landingCount, 1);
}


void tst_AirplaneFlightDetector::outlandingTimeRestartsAfterInterruption()
{
    // The aircraft is slow and low, climbs away, and lands 100 s later. The
    // landing time is the start of the second, uninterrupted slow stretch.
    Scenario s;
    s.takeOff();
    s.fix(600, 60, 500, 20000);
    s.fix(700, 10, 20, 20500);  // slow and low
    s.fix(730, 60, 300, 21000); // fast and high again
    s.fix(800, 10, 20, 22000);  // slow and low
    s.fix(830, 0, 0, 22100);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(860, 0, 0, 22100);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].time, at(800));
}


void tst_AirplaneFlightDetector::noOutlandingWithoutTerrainData()
{
    Scenario s;
    s.terrainHeightFT = NaN;
    s.takeOff();
    s.fix(600, 60, 500, 20000);
    s.fix(700, 0, 0, 20500);
    s.fix(800, 0, 0, 20500);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::noOutlandingHighAboveGround()
{
    // A glider that circles in a strong headwind
    Scenario s;
    s.takeOff();
    s.fix(600, 60, 3000, 20000);
    s.fix(700, 5, 3000, 20100);
    s.fix(800, 5, 3000, 20200);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::flightEndsAfterEighteenHours()
{
    // The takeoff phase starts 10 s into the scenario
    constexpr int eighteenHours = 18 * 3600;

    Scenario s;
    s.terrainHeightFT = NaN;
    s.takeOff();
    s.fix(600, 60, 500, 20000);
    s.fix(10 + eighteenHours, NaN, 0, 20500);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    const auto last = s.fix(11 + eighteenHours, NaN, 0, 20500);
    QCOMPARE(s.state(), FlightDetector::Idle);

    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].time, at(11 + eighteenHours));
    QCOMPARE(s.landings[0].coordinate, last.coordinate);

    // A flight with ground speed above the takeoff speed goes on
    Scenario flying;
    flying.terrainHeightFT = NaN;
    flying.takeOff();
    flying.fix(11 + eighteenHours, 100, 3000, 20500);
    QCOMPARE(flying.state(), FlightDetector::InFlight);
}


void tst_AirplaneFlightDetector::endFlight()
{
    Scenario s;
    s.takeOff();
    const auto position = EDTL.coordinate.atDistanceAndAzimuth(1000, 90);
    s.detector.endFlight(at(500), position);
    QCOMPARE(s.state(), FlightDetector::Idle);

    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].airfield, u"EDTL"_s);
    QCOMPARE(s.landings[0].coordinate, position);
    QCOMPARE(s.landings[0].time, at(500));
    QCOMPARE(s.landings[0].landingCount, 1);

    // In the landing phase, too
    Scenario landing;
    landing.takeOff();
    landing.fix(300, 65, 80, 300);
    QCOMPARE(landing.state(), FlightDetector::LandingPhase);
    landing.detector.endFlight(at(310), EDTF.coordinate);
    QCOMPARE(landing.state(), FlightDetector::Idle);
    QCOMPARE(landing.landings.size(), 1);
    QCOMPARE(landing.landings[0].time, at(310));
}


void tst_AirplaneFlightDetector::endFlightWithoutPosition()
{
    Scenario s;
    s.takeOff();
    s.detector.endFlight(at(500), {});
    QCOMPARE(s.state(), FlightDetector::Idle);

    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].airfield, QString());
    QVERIFY(!s.landings[0].coordinate.isValid());
    QCOMPARE(s.landings[0].time, at(500));
}


void tst_AirplaneFlightDetector::endFlightOnGroundDoesNothing()
{
    Scenario s;
    s.detector.endFlight(at(0), EDTF.coordinate);
    QCOMPARE(s.state(), FlightDetector::Idle);

    s.fix(10, 40, 0);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.detector.endFlight(at(20), EDTF.coordinate);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::resetDetection()
{
    Scenario s;
    s.takeOff();
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.detector.resetDetection();
    QCOMPARE(s.state(), FlightDetector::Idle);
    QVERIFY(s.landings.isEmpty());

    // The next flight starts from scratch
    s.takeOff(1000);
    s.fix(1300, 65, 80, 300);
    s.fullStop(1310);
    QCOMPARE(s.takeoffs.size(), 2);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].landingCount, 1);
}


void tst_AirplaneFlightDetector::fullStopNeedsSixtySeconds()
{
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300); // final
    s.fix(250, 20, 0);       // slow
    s.fix(280, 30, 0, 100);  // faster than the takeoff speed: the slow stretch starts again
    s.fix(290, 20, 0, 200);
    s.fix(349, 5, 0, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    QVERIFY(s.landings.isEmpty());
    s.fix(350, 5, 0, 300);
    QCOMPARE(s.state(), FlightDetector::Idle);

    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].time, at(240));
    QCOMPARE(s.landings[0].landingCount, 1);
    QCOMPARE(s.takeoffs.size(), 1);
}


// Fly a traffic pattern at EDTF with one touch-and-go and a full stop. The
// argument holds the fixes of the touch-and-go, as (seconds, speedKN,
// heightFT), between the final approach at 240 s and the climb-out. Returns
// the landing count of every flight that the detector reports.
QList<int> tst_AirplaneFlightDetector::landingCountsOfPattern(const QList<std::tuple<int, double, double>>& touchAndGo, Units::Speed minimumSpeed)
{
    Scenario s;
    s.minimumSpeed = minimumSpeed;
    s.takeOff();
    s.fix(120, 90, 1000, 1500); // downwind
    s.fix(240, 65, 80, 300);    // final, less than 100 ft above the airfield
    int t = 240;
    for (const auto& [seconds, speedKN, heightFT] : touchAndGo) {
        s.fix(seconds, speedKN, heightFT);
        t = seconds;
    }
    s.fix(t + 5, 60, 50, 200);   // climb-out
    s.fix(t + 15, 65, 250, 600); // more than 200 ft above the airfield
    s.fix(t + 120, 90, 1000, 1500);
    s.fix(t + 240, 65, 80, 300);
    s.fullStop(t + 250);

    QList<int> result;
    for (const auto& landing : std::as_const(s.landings)) {
        result.append(landing.landingCount);
    }
    return result;
}


void tst_AirplaneFlightDetector::touchAndGoIsOneFlight()
{
    // Pattern work gives one flight, whatever the timing of the
    // touch-and-go.
    const QList<int> oneFlightTwoLandings {2};
    const QList<int> oneFlightOneLanding {1};

    // The roll is below the takeoff speed: the touch-and-go is a landing
    QCOMPARE(landingCountsOfPattern({{250, 25, 0}, {260, 15, 0}, {270, 25, 0}}), oneFlightTwoLandings);
    QCOMPARE(landingCountsOfPattern({{250, 25, 0}}), oneFlightTwoLandings);

    // The roll stays above the takeoff speed. This cannot be told from a
    // go-around, and is not counted as a landing.
    QCOMPARE(landingCountsOfPattern({{250, 45, 0}}), oneFlightOneLanding);
    // The same, with more than 60 s between the final approach and the
    // climb-out
    QCOMPARE(landingCountsOfPattern({{250, 60, 20}, {280, 55, 5}, {301, 55, 0}}), oneFlightOneLanding);

    // The slow roll in detail
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(250, 25, 0);
    s.fix(270, 25, 0, 100);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(275, 60, 50, 200);
    s.fix(285, 65, 250, 600);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QVERIFY(s.landings.isEmpty());
    QCOMPARE(s.takeoffs.size(), 1);
}


void tst_AirplaneFlightDetector::stopAndGo()
{
    // The aircraft stands on the runway for 40 s and takes off again: one
    // flight
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300);
    s.fix(250, 20, 0);
    s.fix(260, 0, 0);
    s.fix(290, 0, 0);
    s.fix(300, 40, 0, 100);
    s.fix(310, 65, 250, 600);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(500, 65, 80, 300);
    s.fullStop(510);
    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].landingCount, 2);

    // The aircraft is slow for more than 60 s, for instance because it
    // taxies back, and takes off again: two flights
    Scenario taxiBack;
    taxiBack.takeOff();
    taxiBack.fix(240, 65, 80, 300);
    taxiBack.fullStop(250);
    QCOMPARE(taxiBack.state(), FlightDetector::Idle);
    taxiBack.takeOff(400);
    taxiBack.fix(700, 65, 80, 300);
    taxiBack.fullStop(710);
    QCOMPARE(taxiBack.takeoffs.size(), 2);
    QCOMPARE(taxiBack.landings.size(), 2);
    QCOMPARE(taxiBack.landings[0].landingCount, 1);
    QCOMPARE(taxiBack.landings[1].landingCount, 1);
}


void tst_AirplaneFlightDetector::lowAndFastDoesNotEndFlight()
{
    // A long low pass. No landing is confirmed while the aircraft is faster
    // than the takeoff speed.
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300);
    for (int t = 250; t <= 400; t += 10) {
        s.fix(t, 65, 50, 300 + 3 * (t - 240));
        QCOMPARE(s.state(), FlightDetector::LandingPhase);
    }
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::leavingAirfieldLowAndFast()
{
    // The aircraft leaves the 5 km around the airfield without climbing: the
    // landing phase ends, the flight goes on
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(300, 65, 80, 4000);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(340, 65, 80, 5500);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QVERIFY(s.landings.isEmpty());
    QCOMPARE(s.takeoffs.size(), 1);

    // The pass is not a landing
    s.fix(600, 65, 80, 300);
    s.fullStop(610);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].landingCount, 1);
}


void tst_AirplaneFlightDetector::landingWithoutGroundSpeed()
{
    // Fixes without ground speed count as slow, so the flight ends
    Scenario s;
    s.takeOff();
    s.fix(240, NaN, 80, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(250, NaN, 0);
    s.fix(309, NaN, 0);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(310, NaN, 0);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].time, at(240));
}


void tst_AirplaneFlightDetector::goAroundIsNotALanding()
{
    // A go-around at 50 ft. The aircraft never touches down, and is never
    // slower than the takeoff speed.
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300); // final
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    s.fix(250, 65, 50);
    s.fix(260, 70, 250, 600);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(500, 65, 80, 300);
    s.fullStop(510);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].landingCount, 1);

    // A fix without ground speed is no evidence of a touchdown
    Scenario noSpeed;
    noSpeed.takeOff();
    noSpeed.fix(240, 65, 80, 300);
    noSpeed.fix(250, NaN, 50);
    noSpeed.fix(260, 70, 250, 600);
    QCOMPARE(noSpeed.state(), FlightDetector::InFlight);
    noSpeed.fix(500, 65, 80, 300);
    noSpeed.fullStop(510);
    QCOMPARE(noSpeed.landings.size(), 1);
    QCOMPARE(noSpeed.landings[0].landingCount, 1);

    // The evidence of one landing phase does not carry over to the next: a
    // touch-and-go, then a go-around, then the full stop
    Scenario both;
    both.takeOff();
    both.fix(240, 65, 80, 300);
    both.fix(250, 20, 0);
    both.fix(260, 70, 250, 600);
    both.fix(500, 65, 80, 300);
    both.fix(510, 65, 50);
    both.fix(520, 70, 250, 600);
    both.fix(800, 65, 80, 300);
    both.fullStop(810);
    QCOMPARE(both.landings.size(), 1);
    QCOMPARE(both.landings[0].landingCount, 2);
}


void tst_AirplaneFlightDetector::speedsOfAircraftWithMinimumSpeed()
{
    // Minimum speed 60 kn: the takeoff phase starts at half of it, and is
    // aborted below a quarter of it
    Scenario s;
    s.minimumSpeed = Units::Speed::fromKN(60.0);
    s.fix(0, 29, 0);
    QCOMPARE(s.state(), FlightDetector::Idle);
    s.fix(5, 31, 0, 50);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(10, 16, 0, 100);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(15, 14, 0, 150);
    QCOMPARE(s.state(), FlightDetector::Idle);
}


void tst_AirplaneFlightDetector::takeoffIntoHeadwind()
{
    // Minimum speed 80 km/h (43 kn). The aircraft climbs at 60 kn airspeed
    // into 30 kn of wind, so its ground speed is 30 kn until it turns.
    Scenario s;
    s.minimumSpeed = Units::Speed::fromKMH(80.0);
    s.fix(0, 5, 0);
    s.fix(10, 25, 0, 50);
    QCOMPARE(s.state(), FlightDetector::TakeoffPhase);
    s.fix(20, 30, 100, 200);
    s.fix(40, 30, 400, 500);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(70, 30, 800, 950);
    s.fix(100, 30, 1200, 1400);
    s.fix(130, 90, 1500, 1000); // downwind turn
    s.fix(600, 100, 3000, 15000);

    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.takeoffs[0].time, at(10));
    QVERIFY(s.landings.isEmpty());
}


void tst_AirplaneFlightDetector::stopAndGoIntoHeadwind()
{
    // Minimum speed 60 kn. After a stop of 40 s on the runway, the aircraft
    // takes off into a headwind and stays below 60 kn over the ground. It is
    // moving again, so this is no full stop.
    Scenario s;
    s.minimumSpeed = Units::Speed::fromKN(60.0);
    s.takeOff();
    s.fix(240, 65, 80, 300);
    s.fix(250, 20, 0);
    s.fix(260, 0, 0);
    s.fix(290, 0, 0);
    s.fix(300, 35, 0, 50);
    s.fix(320, 40, 100, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    QVERIFY(s.landings.isEmpty());
    s.fix(330, 40, 250, 500);
    QCOMPARE(s.state(), FlightDetector::InFlight);

    s.fix(500, 65, 80, 300);
    s.fullStop(510);
    QCOMPARE(s.takeoffs.size(), 1);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].landingCount, 2);
}


void tst_AirplaneFlightDetector::touchdownEvidenceUsesMinimumSpeed()
{
    // Minimum speed 55 kn, so the moving speed is 27.5 kn
    const auto minimumSpeed = Units::Speed::fromKN(55.0);

    // A touch-and-go with a roll at 45 kn. That is below the minimum speed,
    // and counts as a landing, although the aircraft keeps moving.
    QCOMPARE(landingCountsOfPattern({{250, 45, 0}}, minimumSpeed), QList<int> {2});

    // A go-around at 65 kn is not a landing
    QCOMPARE(landingCountsOfPattern({{250, 65, 50}}, minimumSpeed), QList<int> {1});
}


void tst_AirplaneFlightDetector::outlandingUsesMovingSpeed()
{
    // Minimum speed 55 kn. The aircraft flies low and at 40 kn over the
    // ground for more than 60 s, for instance into a headwind. It is below
    // its minimum speed, but it is moving, and has not landed.
    Scenario s;
    s.minimumSpeed = Units::Speed::fromKN(55.0);
    s.takeOff();
    s.fix(600, 60, 500, 20000);
    s.fix(700, 40, 20, 20500);
    s.fix(730, 40, 20, 21100);
    s.fix(760, 40, 20, 21700);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QVERIFY(s.landings.isEmpty());

    // Below the moving speed, it has
    s.fix(800, 10, 0, 22000);
    s.fix(830, 0, 0, 22050);
    s.fix(860, 0, 0, 22050);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].time, at(800));
}


void tst_AirplaneFlightDetector::airfieldWithoutElevationIsIgnored()
{
    // The airfield has no elevation. The aircraft and the terrain are at
    // 244 m, as in the other tests. The detector cannot compare the altitude
    // with the airfield, and does not start a takeoff phase that it could
    // never confirm.
    Scenario s(QList<FlightDetector::Airfield> {{u"EDTF"_s, {48.0227, 7.8327}}});
    s.takeOff();
    s.fix(120, 90, 1000, 3000);
    s.fix(600, 100, 3000, 15000);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QVERIFY(s.signalOrder.isEmpty());

    // It does not give its name to a flight either
    Scenario landing({EDTF, {u"XXXX"_s, {48.3693, 7.8277}}});
    landing.takeOff();
    landing.detector.endFlight(at(500), QGeoCoordinate(48.3693, 7.8277));
    QCOMPARE(landing.landings.size(), 1);
    QCOMPARE(landing.landings[0].airfield, QString());
}


void tst_AirplaneFlightDetector::takeoffAndLandingAreReportedBeforeStateChange()
{
    // A flight with a full stop
    Scenario s;
    s.takeOff();
    s.fix(240, 65, 80, 300);
    s.fullStop(250);
    const QStringList flight {u"state"_s,                // takeoff phase
                              u"takeoff"_s, u"state"_s,  // in flight
                              u"state"_s,                // landing phase
                              u"landing"_s, u"state"_s}; // idle
    QCOMPARE(s.signalOrder, flight);

    // The detector is in its new state at every signal
    const QList<FlightDetector::DetectionState> states {FlightDetector::TakeoffPhase,
                                                        FlightDetector::InFlight, FlightDetector::InFlight,
                                                        FlightDetector::LandingPhase,
                                                        FlightDetector::Idle, FlightDetector::Idle};
    QCOMPARE(s.stateAtSignal, states);

    // A flight that is ended by hand
    Scenario manual;
    manual.takeOff();
    manual.detector.endFlight(at(500), EDTF.coordinate);
    const QStringList endedByHand {u"state"_s, u"takeoff"_s, u"state"_s, u"landing"_s, u"state"_s};
    QCOMPARE(manual.signalOrder, endedByHand);

    // An outlanding
    Scenario outlanding;
    outlanding.takeOff();
    outlanding.fix(600, 60, 500, 20000);
    outlanding.fix(700, 10, 20, 20500);
    outlanding.fix(760, 0, 0, 20600);
    QCOMPARE(outlanding.signalOrder, endedByHand);
}


void tst_AirplaneFlightDetector::landingCountOfFlightInProgress()
{
    Scenario s;
    QCOMPARE(s.detector.landingCount(), 0);
    s.takeOff();
    QCOMPARE(s.detector.landingCount(), 0);

    // A touch-and-go
    s.fix(240, 65, 80, 300);
    s.fix(250, 20, 0);
    QCOMPARE(s.detector.landingCount(), 0);
    s.fix(260, 70, 250, 600);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QCOMPARE(s.detector.landingCount(), 1);

    // The landing that ends the flight is reported, and the count starts anew
    s.fix(500, 65, 80, 300);
    s.fullStop(510);
    QCOMPARE(s.landings[0].landingCount, 2);
    QCOMPARE(s.detector.landingCount(), 0);
}


void tst_AirplaneFlightDetector::resumeFlight()
{
    // The app ended during a flight that started at 10 s and had one
    // touch-and-go. The detector of the new process takes the flight up.
    Scenario s;
    s.detector.resumeFlight(at(10), 1);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    QCOMPARE(s.detector.landingCount(), 1);
    QCOMPARE(s.signalOrder, QStringList {u"state"_s});
    QVERIFY(s.takeoffs.isEmpty());

    // The flight goes on and ends by the usual rules
    s.fix(600, 90, 1000, 1500);
    QCOMPARE(s.state(), FlightDetector::InFlight);
    s.fix(700, 65, 80, 300);
    QCOMPARE(s.state(), FlightDetector::LandingPhase);
    const auto stop = s.fullStop(710);
    QCOMPARE(s.state(), FlightDetector::Idle);
    QVERIFY(s.takeoffs.isEmpty());
    QCOMPARE(s.landings.size(), 1);
    QCOMPARE(s.landings[0].airfield, u"EDTF"_s);
    QCOMPARE(s.landings[0].time, at(700));
    QCOMPARE(s.landings[0].coordinate, stop.coordinate);
    QCOMPARE(s.landings[0].landingCount, 2);

    // The aircraft has landed while the app was not running: the resumed
    // flight ends as an outlanding does, or by a full stop at an airfield
    Scenario landed;
    landed.detector.resumeFlight(at(10), 0);
    landed.fix(600, 0, 0, 20000);
    landed.fix(660, 0, 0, 20000);
    QCOMPARE(landed.state(), FlightDetector::Idle);
    QCOMPARE(landed.landings.size(), 1);
    QCOMPARE(landed.landings[0].time, at(600));
    QCOMPARE(landed.landings[0].landingCount, 1);

    Scenario parked;
    parked.detector.resumeFlight(at(10), 0);
    parked.fix(600, 0, 0);
    QCOMPARE(parked.state(), FlightDetector::LandingPhase);
    parked.fix(610, 0, 0); // the 60 s of the full stop start with the first fix of the landing phase
    parked.fix(660, 0, 0);
    QCOMPARE(parked.state(), FlightDetector::LandingPhase);
    parked.fix(670, 0, 0);
    QCOMPARE(parked.state(), FlightDetector::Idle);
    QCOMPARE(parked.landings.size(), 1);
    QCOMPARE(parked.landings[0].airfield, u"EDTF"_s);
    QCOMPARE(parked.landings[0].landingCount, 1);

    // The resumed flight knows its start time: the 18-hour limit counts from
    // the takeoff
    Scenario longFlight;
    longFlight.terrainHeightFT = NaN;
    longFlight.detector.resumeFlight(at(10), 0);
    longFlight.fix(600, 60, 500, 20000);
    longFlight.fix(11 + 18 * 3600, NaN, 0, 20500);
    QCOMPARE(longFlight.state(), FlightDetector::Idle);

    // A detector that is not idle does not resume, nor one without start time
    Scenario busy;
    busy.takeOff();
    busy.fix(240, 65, 80, 300);
    busy.fix(250, 20, 0);
    busy.fix(260, 70, 250, 600);
    busy.detector.resumeFlight(at(5), 7);
    QCOMPARE(busy.detector.landingCount(), 1);

    Scenario noStart;
    noStart.detector.resumeFlight({}, 1);
    QCOMPARE(noStart.state(), FlightDetector::Idle);
    QVERIFY(noStart.signalOrder.isEmpty());
}


QTEST_GUILESS_MAIN(tst_AirplaneFlightDetector)
#include "tst_AirplaneFlightDetector.moc"
