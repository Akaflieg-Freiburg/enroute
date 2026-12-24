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

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>

#include <cmath>
#include <memory>

#include "flightlog/FlightRecorder.h"
#include "flightlog/FlightSession.h"

using namespace Qt::Literals::StringLiterals;
using Flightlog::Flight;
using Flightlog::FlightDetector;
using Flightlog::FlightRecorder;
using Flightlog::FlightSession;


namespace {

// The airfield of all flights in this test
const FlightDetector::Airfield EDTF {u"EDTF"_s, {48.0227, 7.8327, 244.0}};

// Time of a fix, in seconds after the start of the scenario
QDateTime at(int seconds)
{
    return QDateTime(QDate(2026, 6, 1), QTime(10, 0), QTimeZone::UTC).addSecs(seconds);
}


// The app, as the session sees it. The list 'log' stands for the flight log
// with its database: it outlasts a restart of the session.
class Host : public FlightSession::Host
{
public:
    [[nodiscard]] auto findFlight(const QUuid& uuid) const -> std::optional<Flight> override
    {
        for (const auto& flight : log) {
            if (flight.uuid() == uuid) {
                return flight;
            }
        }
        return {};
    }

    auto storeFlight(const Flight& flight, QString* error) -> bool override
    {
        if (refuseWrites) {
            if (error != nullptr) {
                *error = u"test: write refused"_s;
            } else {
                failuresReportedByHost++;
            }
            return false;
        }
        for (auto& stored : log) {
            if (stored.uuid() == flight.uuid()) {
                stored = flight;
                return true;
            }
        }
        log.append(flight);
        return true;
    }

    [[nodiscard]] auto detectionEnabled() const -> bool override { return detection; }
    [[nodiscard]] auto trackRecordingEnabled() const -> bool override { return recording; }
    [[nodiscard]] auto aircraftName() const -> QString override { return u"D-TEST"_s; }
    [[nodiscard]] auto currentTime() const -> QDateTime override { return now; }

    QList<Flight> log;
    bool refuseWrites {false};
    int failuresReportedByHost {0};
    bool detection {true};
    bool recording {true};
    QDateTime now {at(0)};
};


// A session with its recorder and its host, the directory that they write
// to, and what the session has reported
class World
{
public:
    World()
    {
        start();
    }

    // The app ends, without notice, and starts again. The host with its
    // flight log and the files outlast that. The new app does what
    // FlightLog does at startup.
    void restart()
    {
        session.reset();
        recorder.reset();
        events.clear();
        flightsInProgress.clear();
        start();
        session->loadUnsavedFlights();
        session->resumeFlightInProgress();
    }

    // Feed one fix into the session. The time of the fix is also the time
    // of the app's clock.
    //
    // seconds    time, see at()
    // speedKN    ground speed
    // heightFT   height above the airfield
    // distanceM  distance from the airfield, to the north
    void fix(int seconds, double speedKN, double heightFT, double distanceM = 0.0)
    {
        FlightDetector::Input input;
        input.timestamp = at(seconds).addMSecs(msecs);
        input.coordinate = EDTF.coordinate.atDistanceAndAzimuth(distanceM, 0.0);
        input.groundSpeed = Units::Speed::fromKN(speedKN);
        input.altitudeAMSL = Units::Distance::fromM(EDTF.coordinate.altitude()) + Units::Distance::fromFT(heightFT);
        input.coordinate.setAltitude(input.altitudeAMSL.toM());
        input.altitudeAGL = Units::Distance::fromFT(heightFT);
        host.now = input.timestamp;
        session->processFix(input, input.altitudeAMSL);
    }

    // Taxi, takeoff roll and climb. The takeoff is at 'seconds' + 10, and
    // the detector confirms it with the last fix, at 'seconds' + 30.
    void takeOff(int seconds = 0)
    {
        fix(seconds, 5, 0);
        fix(seconds + 10, 40, 0, 100);
        fix(seconds + 20, 60, 100, 400);
        fix(seconds + 30, 70, 250, 800);
    }

    // Approach, roll out and stand still. The landing is at 'seconds', and
    // the detector confirms it with the last fix, at 'seconds' + 70.
    void land(int seconds)
    {
        fix(seconds, 65, 80, 300);
        fix(seconds + 10, 20, 0);
        fix(seconds + 40, 5, 0);
        fix(seconds + 70, 0, 0);
    }

    // A touch-and-go, from 'seconds' to 'seconds' + 20
    void touchAndGo(int seconds)
    {
        fix(seconds, 65, 80, 300);
        fix(seconds + 10, 20, 0);
        fix(seconds + 20, 70, 250, 600);
    }

    [[nodiscard]] auto state() const { return session->detectionState(); }

    // Names of the track files on disk, sorted
    [[nodiscard]] auto trackFiles() const -> QStringList
    {
        return QDir(dir.path() + u"/tracks"_s).entryList({u"*.igc"_s}, QDir::Files, QDir::Name);
    }

    // Number of points in a track file, -1 if there is no such file
    [[nodiscard]] auto pointsInTrackFile(const QString& name) const -> int
    {
        QFile file(dir.path() + u"/tracks/"_s + name);
        if (name.isEmpty() || !file.open(QIODevice::ReadOnly)) {
            return -1;
        }
        int points = 0;
        while (!file.atEnd()) {
            if (file.readLine().startsWith('B')) {
                points++;
            }
        }
        return points;
    }

    [[nodiscard]] auto noteFile() const -> QString { return dir.path() + u"/flight-in-progress.json"_s; }
    [[nodiscard]] auto unsavedFlightsFile() const -> QString { return dir.path() + u"/unsaved-flights.json"_s; }

    // The note of the flight in progress, empty if there is none
    [[nodiscard]] auto note() const -> QJsonObject
    {
        QFile file(noteFile());
        if (!file.open(QIODevice::ReadOnly)) {
            return {};
        }
        return QJsonDocument::fromJson(file.readAll()).object();
    }

    // Milliseconds added to the time of every fix, see fix()
    int msecs {0};

    QTemporaryDir dir;
    Host host;
    std::unique_ptr<FlightRecorder> recorder;
    std::unique_ptr<FlightSession> session;

    // The signals of the session in the order of their emission
    QStringList events;

    // At every flightInProgressChanged(): the flight in progress
    QList<QUuid> flightsInProgress;

    // Arguments of the last flightCompleted()
    QUuid completedUuid;
    QString completedTrackFile;
    QGeoPath completedTrackPath;

    // Arguments of the last flightNotSaved()
    QString notSavedReason;

    // At the last takeoffDetected(): was the flight in progress in the log?
    bool flightInLogAtTakeoff {false};

    // At the last landingDetected(): was there still a flight in progress?
    bool flightInProgressAtLanding {true};

private:
    void start()
    {
        recorder = std::make_unique<FlightRecorder>(dir.path() + u"/tracks"_s);
        session = std::make_unique<FlightSession>(
            &host, recorder.get(),
            [](const QGeoCoordinate& /*position*/) -> std::optional<FlightDetector::Airfield> { return EDTF; },
            dir.path());

        QObject::connect(session.get(), &FlightSession::detectionStateChanged, session.get(), [this]() {
            static const QStringList names {u"Idle"_s, u"TakeoffPhase"_s, u"InFlight"_s, u"LandingPhase"_s};
            events.append(u"state "_s + names.at(session->detectionState()));
        });
        QObject::connect(session.get(), &FlightSession::flightInProgressChanged, session.get(),
                         [this]() { flightsInProgress.append(session->flightInProgress()); });
        QObject::connect(session.get(), &FlightSession::takeoffDetected, session.get(),
                         [this](const QString& departureICAO, const QDateTime& /*startTime*/) {
                             events.append(u"takeoff "_s + departureICAO);
                             flightInLogAtTakeoff = host.findFlight(session->flightInProgress()).has_value();
                         });
        QObject::connect(session.get(), &FlightSession::flightCompleted, session.get(),
                         [this](const QUuid& uuid, const QString& trackFile, const QGeoPath& trackPath) {
                             events.append(u"completed"_s);
                             completedUuid = uuid;
                             completedTrackFile = trackFile;
                             completedTrackPath = trackPath;
                         });
        QObject::connect(session.get(), &FlightSession::landingDetected, session.get(),
                         [this](const QString& arrivalICAO, const QDateTime& /*landingTime*/) {
                             events.append(u"landing "_s + arrivalICAO);
                             flightInProgressAtLanding = !session->flightInProgress().isNull();
                         });
        QObject::connect(session.get(), &FlightSession::trackNotSaved, session.get(),
                         [this](const QString& departureICAO) { events.append(u"trackNotSaved "_s + departureICAO); });
        QObject::connect(session.get(), &FlightSession::flightNotSaved, session.get(),
                         [this](const QString& departureICAO, const QString& reason) {
                             events.append(u"flightNotSaved "_s + departureICAO);
                             notSavedReason = reason;
                         });
    }
};

} // namespace


class tst_FlightSession : public QObject
{
    Q_OBJECT

private slots:
    // A flight from takeoff to landing
    void flightIsLoggedAtTakeoffAndCompletedAtLanding();
    void signalsOfAFlight();
    void flightInProgressIsAnnounced();
    void noteOfTheFlightInProgress();
    void touchAndGoIsCounted();
    void timesOfADetectedFlightAreKeptToTheSecond();
    void twoFlightsGetTwoEntries();
    void takeoffPhaseWithoutTakeoffLeavesNothing();
    void flightEndedByHand();
    void fixWithoutPositionIsIgnored();

    // Settings
    void noFlightWhileDetectionIsOff();
    void detectionOffResetsTheDetector();
    void stopDetectionEndsTheFlightInProgress();
    void flightWithoutTrackRecording();
    void recordingSwitchedOffDuringTheFlight();
    void recordingSwitchedOnDuringTheFlight();

    // The flight cannot be stored
    void flightRefusedAtTakeoffIsStoredAtLanding();
    void flightRefusedAtLandingIsKeptAndStoredLater();
    void flightRefusedAtTakeoffAndLandingIsKeptAndStoredLater();
    void unsavedFlightsOutlastTheApp();
    void unsavedLandingDoesNotReplaceTheLandingThatThePilotEntered();
    void unsavedLandingKeepsWhatThePilotEdited();
    void unsavedFlightWhoseTrackIsGoneIsStoredWithoutTrack();
    void unsavedFlightsFileWithoutFlightsIsRemoved();

    // The app ends during the flight
    void flightIsResumedAfterRestart();
    void resumedFlightKeepsItsTouchAndGoes();
    void flightIsNotResumedAfterTenMinutes();
    void flightIsNotResumedIfDetectionIsOff();
    void flightIsNotResumedIfItIsNotInTheLog();
    void flightIsNotResumedIfItHasALandingTime();
    void damagedNoteIsIgnored();

    // Flights are removed from the log
    void removedFlightInProgressIsGivenUp();
    void removingAnotherFlightDoesNotEndTheFlightInProgress();
    void removedUnsavedFlightIsGivenUp();
    void clearedLogGivesUpAllFlights();
};


void tst_FlightSession::flightIsLoggedAtTakeoffAndCompletedAtLanding()
{
    World w;
    QVERIFY(w.host.log.isEmpty());
    QVERIFY(w.session->flightInProgress().isNull());

    w.takeOff();
    QCOMPARE(w.state(), FlightDetector::InFlight);

    // The entry is in the log from the takeoff on
    QCOMPARE(w.host.log.size(), 1);
    const auto uuid = w.host.log[0].uuid();
    QCOMPARE(w.session->flightInProgress(), uuid);
    QCOMPARE(w.host.log[0].departureICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].aircraftCallsign(), u"D-TEST"_s);
    QVERIFY(w.host.log[0].departureCoordinate().isValid());
    QVERIFY(!w.host.log[0].landingTime().isValid());
    QVERIFY(w.host.log[0].arrivalICAO().isEmpty());

    // The track is written to its file as it is recorded, and the entry
    // names the file. The two fixes of the takeoff phase are in it.
    QCOMPARE(w.trackFiles(), QStringList {u"track_20260601_100010.igc"_s});
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 2);
    w.fix(600, 100, 3000, 15000);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 3);

    w.land(1200);
    QCOMPARE(w.state(), FlightDetector::Idle);

    // The landing completes the same entry
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].uuid(), uuid);
    QCOMPARE(w.host.log[0].departureICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].landingCount(), 1);
    QVERIFY(w.host.log[0].arrivalCoordinate().isValid());
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 7);

    // Nothing is left over
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QCOMPARE(w.host.failuresReportedByHost, 0);
}


void tst_FlightSession::signalsOfAFlight()
{
    World w;
    w.takeOff();
    QCOMPARE(w.events, (QStringList {u"state TakeoffPhase"_s, u"takeoff EDTF"_s, u"state InFlight"_s}));
    QVERIFY(w.flightInLogAtTakeoff);

    const auto uuid = w.session->flightInProgress();
    w.events.clear();
    w.land(1200);
    QCOMPARE(w.events, (QStringList {u"state LandingPhase"_s, u"completed"_s, u"landing EDTF"_s, u"state Idle"_s}));
    QVERIFY(!w.flightInProgressAtLanding);

    // flightCompleted() names the flight and hands over its track
    QCOMPARE(w.completedUuid, uuid);
    QCOMPARE(w.completedTrackFile, u"track_20260601_100010.igc"_s);
    QCOMPARE(w.completedTrackPath.path().size(), 6);
}


void tst_FlightSession::flightInProgressIsAnnounced()
{
    // From the confirmed takeoff to the landing. The takeoff phase has no
    // flight yet.
    {
        World w;
        w.fix(0, 5, 0);
        w.fix(10, 40, 0, 100);
        QCOMPARE(w.state(), FlightDetector::TakeoffPhase);
        QVERIFY(w.flightsInProgress.isEmpty());
        w.fix(20, 60, 100, 400);
        w.fix(30, 70, 250, 800);
        QCOMPARE(w.state(), FlightDetector::InFlight);
        const auto uuid = w.session->flightInProgress();
        QVERIFY(!uuid.isNull());
        QCOMPARE(w.flightsInProgress, QList<QUuid> {uuid});

        // A touch-and-go does not change the flight
        w.touchAndGo(240);
        QCOMPARE(w.flightsInProgress, QList<QUuid> {uuid});

        w.land(1200);
        QCOMPARE(w.flightsInProgress, (QList<QUuid> {uuid, QUuid()}));
    }

    // The flight in progress is removed. Removing another flight changes
    // nothing.
    {
        World w;
        w.takeOff();
        w.land(600);
        const auto first = w.host.log[0].uuid();
        w.takeOff(1000);
        const auto second = w.session->flightInProgress();
        w.flightsInProgress.clear();
        w.session->giveUpFlight(first);
        QVERIFY(w.flightsInProgress.isEmpty());
        w.session->giveUpFlight(second);
        QCOMPARE(w.flightsInProgress, QList<QUuid> {QUuid()});
    }

    // The log is cleared; nothing is announced if no flight is in progress
    {
        World w;
        w.session->giveUpAllFlights();
        QVERIFY(w.flightsInProgress.isEmpty());
        w.takeOff();
        w.flightsInProgress.clear();
        w.session->giveUpAllFlights();
        QCOMPARE(w.flightsInProgress, QList<QUuid> {QUuid()});
    }

    // Detection is switched off
    {
        World w;
        w.takeOff();
        w.flightsInProgress.clear();
        w.host.detection = false;
        w.session->stopDetection();
        QCOMPARE(w.flightsInProgress, QList<QUuid> {QUuid()});
    }

    // The app ends during the flight and takes it up again
    {
        World w;
        w.takeOff();
        const auto uuid = w.session->flightInProgress();
        w.host.now = at(330);
        w.restart();
        QCOMPARE(w.flightsInProgress, QList<QUuid> {uuid});
    }
}


void tst_FlightSession::noteOfTheFlightInProgress()
{
    World w;
    w.fix(0, 5, 0);
    w.fix(10, 40, 0, 100);
    QCOMPARE(w.state(), FlightDetector::TakeoffPhase);
    QVERIFY(!QFile::exists(w.noteFile()));

    w.fix(20, 60, 100, 400);
    w.fix(30, 70, 250, 800);
    QCOMPARE(w.state(), FlightDetector::InFlight);

    // The note names the flight, and says when it was written
    auto note = w.note();
    QCOMPARE(QUuid::fromString(note[u"uuid"_s].toString()), w.session->flightInProgress());
    QCOMPARE(note[u"landingCount"_s].toInt(), 0);
    QCOMPARE(QDateTime::fromString(note[u"lastSeen"_s].toString(), Qt::ISODate), at(30));

    // A change of the state writes it anew
    w.fix(240, 65, 80, 300);
    QCOMPARE(w.state(), FlightDetector::LandingPhase);
    note = w.note();
    QCOMPARE(QDateTime::fromString(note[u"lastSeen"_s].toString(), Qt::ISODate), at(240));

    // The landing removes it
    w.fix(250, 20, 0);
    w.fix(280, 5, 0);
    w.fix(310, 0, 0);
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(!QFile::exists(w.noteFile()));
}


void tst_FlightSession::touchAndGoIsCounted()
{
    World w;
    w.takeOff();
    w.touchAndGo(240);
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(!w.host.log[0].landingTime().isValid());
    QCOMPARE(w.note()[u"landingCount"_s].toInt(), 1);

    w.land(500);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingCount(), 2);
    QCOMPARE(w.host.log[0].landingTime(), at(500));
}


void tst_FlightSession::timesOfADetectedFlightAreKeptToTheSecond()
{
    // Fixes whose times have milliseconds, as from a GPS receiver. The
    // flight log stores times to the second; the flight that the session
    // writes is in that precision from the start, so that it equals its
    // stored copy.
    World w;
    w.msecs = 483;
    w.takeOff();
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].startTime().time().msec(), 0);

    // After a restart the flight is resumed and completed
    w.fix(300, 100, 3000, 15000);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::InFlight);
    w.land(1200);
    QCOMPARE(w.state(), FlightDetector::Idle);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].landingTime().time().msec(), 0);
}


void tst_FlightSession::twoFlightsGetTwoEntries()
{
    World w;
    w.takeOff();
    w.land(600);
    w.takeOff(1000);
    QCOMPARE(w.host.log.size(), 2);
    QVERIFY(w.host.log[0].uuid() != w.host.log[1].uuid());
    QCOMPARE(w.session->flightInProgress(), w.host.log[1].uuid());
    QVERIFY(w.host.log[0].landingTime().isValid());
    QVERIFY(!w.host.log[1].landingTime().isValid());

    w.land(1600);
    QCOMPARE(w.host.log.size(), 2);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].landingTime(), at(600));
    QCOMPARE(w.host.log[1].startTime(), at(1010));
    QCOMPARE(w.host.log[1].landingTime(), at(1600));

    // Each flight has its own track, and the second track does not contain
    // points of the first
    QCOMPARE(w.trackFiles(), (QStringList {u"track_20260601_100010.igc"_s, u"track_20260601_101650.igc"_s}));
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.host.log[1].trackFile(), u"track_20260601_101650.igc"_s);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 6);
    QCOMPARE(w.pointsInTrackFile(w.host.log[1].trackFile()), 6);
}


void tst_FlightSession::takeoffPhaseWithoutTakeoffLeavesNothing()
{
    World w;
    w.fix(0, 40, 0);
    QCOMPARE(w.state(), FlightDetector::TakeoffPhase);
    w.fix(10, 35, 0, 100);
    QVERIFY(!w.recorder->trackGeoPath().isEmpty());
    w.fix(20, 10, 0, 150); // the takeoff is aborted
    QCOMPARE(w.state(), FlightDetector::Idle);

    QVERIFY(w.host.log.isEmpty());
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(w.trackFiles().isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));
    QCOMPARE(w.events, (QStringList {u"state TakeoffPhase"_s, u"state Idle"_s}));

    // The points of the aborted takeoff are not in the track of the flight
    // that follows
    w.takeOff(100);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 2);
}


void tst_FlightSession::flightEndedByHand()
{
    World w;
    w.takeOff();
    w.fix(600, 100, 3000, 15000);
    const auto position = EDTF.coordinate.atDistanceAndAzimuth(200, 0.0);
    w.session->endFlight(at(700), position);

    QCOMPARE(w.state(), FlightDetector::Idle);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(700));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].arrivalCoordinate(), position);
    QCOMPARE(w.host.log[0].landingCount(), 1);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 3);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(!QFile::exists(w.noteFile()));

    // On the ground, endFlight() does nothing
    w.events.clear();
    w.session->endFlight(at(800), position);
    QVERIFY(w.events.isEmpty());
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(700));
}


void tst_FlightSession::fixWithoutPositionIsIgnored()
{
    World w;
    w.takeOff();
    w.events.clear();
    w.session->processFix({});
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QVERIFY(w.events.isEmpty());
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 2);
    QCOMPARE(w.recorder->trackGeoPath().path().size(), 2);
}


void tst_FlightSession::noFlightWhileDetectionIsOff()
{
    World w;
    w.host.detection = false;
    w.takeOff();
    w.land(600);
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.host.log.isEmpty());
    QVERIFY(w.events.isEmpty());
    QVERIFY(w.trackFiles().isEmpty());
}


void tst_FlightSession::detectionOffResetsTheDetector()
{
    // The takeoff phase ends with the next fix after detection is switched
    // off, also if that fix has no position
    World w;
    w.fix(0, 40, 0);
    w.fix(10, 45, 0, 100);
    QCOMPARE(w.state(), FlightDetector::TakeoffPhase);
    w.host.detection = false;
    w.session->processFix({});
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(w.host.log.isEmpty());
}


void tst_FlightSession::stopDetectionEndsTheFlightInProgress()
{
    World w;
    w.takeOff();
    w.fix(600, 100, 3000, 15000);
    const auto trackFile = w.host.log[0].trackFile();

    w.host.detection = false;
    w.session->stopDetection();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));

    // The entry stays in the log as it was, for the pilot to complete. No
    // landing is reported.
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(!w.host.log[0].landingTime().isValid());
    QCOMPARE(w.host.log[0].trackFile(), trackFile);
    QCOMPARE(w.pointsInTrackFile(trackFile), 3);
    QVERIFY(!w.events.contains(u"completed"_s));
    QVERIFY(!w.events.contains(u"landing EDTF"_s));

    // Nothing happens to it later either
    w.session->endFlight(at(700), EDTF.coordinate);
    w.host.detection = true;
    w.land(800);
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(!w.host.log[0].landingTime().isValid());

    // Without a flight in progress, stopDetection() changes nothing
    w.session->stopDetection();
    QCOMPARE(w.host.log.size(), 1);
}


void tst_FlightSession::flightWithoutTrackRecording()
{
    World w;
    w.host.recording = false;
    w.takeOff();
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(w.host.log[0].trackFile().isEmpty());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());

    w.land(600);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(600));
    QVERIFY(w.host.log[0].trackFile().isEmpty());
    QVERIFY(w.trackFiles().isEmpty());
    QVERIFY(w.completedTrackFile.isEmpty());
    QVERIFY(w.completedTrackPath.isEmpty());
    QVERIFY(!w.events.contains(u"trackNotSaved EDTF"_s));
}


void tst_FlightSession::recordingSwitchedOffDuringTheFlight()
{
    World w;
    w.takeOff();
    QCOMPARE(w.trackFiles().size(), 1);
    w.host.recording = false;
    w.fix(600, 100, 3000, 15000);
    w.land(1200);

    // The track is not kept: the file is deleted, and the entry does not
    // name it
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QVERIFY(w.host.log[0].trackFile().isEmpty());
    QVERIFY(w.trackFiles().isEmpty());
    QVERIFY(w.completedTrackFile.isEmpty());
    QVERIFY(w.completedTrackPath.isEmpty());
}


void tst_FlightSession::recordingSwitchedOnDuringTheFlight()
{
    World w;
    w.host.recording = false;
    w.takeOff();
    QVERIFY(w.trackFiles().isEmpty());
    w.host.recording = true;
    w.fix(600, 100, 3000, 15000);

    // The track starts when recording is switched on
    QCOMPARE(w.trackFiles().size(), 1);
    QCOMPARE(w.host.log[0].trackFile(), w.trackFiles().at(0));
    w.land(1200);
    QCOMPARE(w.host.log[0].trackFile(), w.trackFiles().at(0));
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 5);
}


void tst_FlightSession::flightRefusedAtTakeoffIsStoredAtLanding()
{
    World w;
    w.host.refuseWrites = true;
    w.takeOff();
    QCOMPARE(w.state(), FlightDetector::InFlight);

    // The flight is not in the log. The host has been asked to report the
    // failure, once. The session follows the flight all the same.
    QVERIFY(w.host.log.isEmpty());
    QCOMPARE(w.host.failuresReportedByHost, 1);
    QVERIFY(!w.session->flightInProgress().isNull());
    QVERIFY(!w.flightInLogAtTakeoff);
    QCOMPARE(w.trackFiles().size(), 1);
    w.fix(600, 100, 3000, 15000);
    QCOMPARE(w.host.failuresReportedByHost, 1);

    w.host.refuseWrites = false;
    w.land(1200);

    // The landing stores the whole flight
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].uuid(), w.completedUuid);
    QCOMPARE(w.host.log[0].departureICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].aircraftCallsign(), u"D-TEST"_s);
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].trackFile(), w.trackFiles().at(0));
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 7);
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!w.events.contains(u"flightNotSaved EDTF"_s));
    QCOMPARE(w.host.failuresReportedByHost, 1);
}


void tst_FlightSession::flightRefusedAtLandingIsKeptAndStoredLater()
{
    World w;
    w.takeOff();
    const auto uuid = w.session->flightInProgress();
    w.host.refuseWrites = true;
    w.land(1200);
    QCOMPARE(w.state(), FlightDetector::Idle);

    // The session reports the failure itself, with the reason, and keeps
    // the flight. The log has the entry as stored at takeoff.
    QCOMPARE(w.events, (QStringList {u"state TakeoffPhase"_s, u"takeoff EDTF"_s, u"state InFlight"_s, u"state LandingPhase"_s,
                                     u"flightNotSaved EDTF"_s, u"completed"_s, u"landing EDTF"_s, u"state Idle"_s}));
    QCOMPARE(w.notSavedReason, u"test: write refused"_s);
    QCOMPARE(w.host.failuresReportedByHost, 0);
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(!w.host.log[0].landingTime().isValid());
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    QCOMPARE(w.session->unsavedFlights().at(0).uuid(), uuid);
    QCOMPARE(w.session->unsavedFlights().at(0).landingTime(), at(1200));
    QVERIFY(QFile::exists(w.unsavedFlightsFile()));
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(!QFile::exists(w.noteFile()));

    // The track is complete and on disk
    QCOMPARE(w.completedTrackFile, w.trackFiles().at(0));
    QCOMPARE(w.pointsInTrackFile(w.completedTrackFile), 6);

    // Trying again while the log still refuses changes nothing, and is not
    // reported
    w.events.clear();
    w.session->storeUnsavedFlights();
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    QVERIFY(QFile::exists(w.unsavedFlightsFile()));
    QVERIFY(w.events.isEmpty());
    QCOMPARE(w.host.failuresReportedByHost, 0);

    // Once the log accepts writes, the landing completes the entry
    w.host.refuseWrites = false;
    w.session->storeUnsavedFlights();
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].uuid(), uuid);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].landingCount(), 1);
    QCOMPARE(w.host.log[0].trackFile(), w.trackFiles().at(0));
}


void tst_FlightSession::flightRefusedAtTakeoffAndLandingIsKeptAndStoredLater()
{
    World w;
    w.host.refuseWrites = true;
    w.takeOff();
    w.land(1200);
    QVERIFY(w.host.log.isEmpty());
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    QVERIFY(w.events.contains(u"flightNotSaved EDTF"_s));

    // A new flight in the meantime does not disturb the one that is waiting
    w.host.refuseWrites = false;
    w.takeOff(2000);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.session->unsavedFlights().size(), 1);

    w.session->storeUnsavedFlights();
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QCOMPARE(w.host.log.size(), 2);
    const auto& stored = (w.host.log[0].startTime() == at(10)) ? w.host.log[0] : w.host.log[1];
    QCOMPARE(stored.startTime(), at(10));
    QCOMPARE(stored.departureICAO(), u"EDTF"_s);
    QCOMPARE(stored.landingTime(), at(1200));
    QCOMPARE(stored.arrivalICAO(), u"EDTF"_s);
    QCOMPARE(stored.aircraftCallsign(), u"D-TEST"_s);
    QCOMPARE(stored.trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.pointsInTrackFile(stored.trackFile()), 6);
}


void tst_FlightSession::unsavedFlightsOutlastTheApp()
{
    World w;
    w.takeOff();
    const auto uuid = w.session->flightInProgress();
    w.host.refuseWrites = true;
    w.land(1200);
    QCOMPARE(w.session->unsavedFlights().size(), 1);

    // The app starts again while the log still refuses writes
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    QCOMPARE(w.session->unsavedFlights().at(0).uuid(), uuid);
    QCOMPARE(w.session->unsavedFlights().at(0).landingTime(), at(1200));
    QCOMPARE(w.session->unsavedFlights().at(0).trackFile(), u"track_20260601_100010.igc"_s);
    QVERIFY(QFile::exists(w.unsavedFlightsFile()));
    QVERIFY(!w.host.log[0].landingTime().isValid());

    // The app starts again when the log accepts writes
    w.host.refuseWrites = false;
    w.restart();
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].uuid(), uuid);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.host.failuresReportedByHost, 0);
}


void tst_FlightSession::unsavedLandingDoesNotReplaceTheLandingThatThePilotEntered()
{
    World w;
    w.takeOff();
    w.host.refuseWrites = true;
    w.land(1200);
    w.host.refuseWrites = false;

    // The pilot completes the entry by hand before the session tries again
    w.host.log[0].setLandingTime(at(1500));
    w.host.log[0].setArrivalICAO(u"EDTL"_s);
    w.session->storeUnsavedFlights();

    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(1500));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTL"_s);
}


void tst_FlightSession::unsavedLandingKeepsWhatThePilotEdited()
{
    World w;
    w.takeOff();
    w.host.refuseWrites = true;
    w.land(1200);
    w.host.refuseWrites = false;

    // The pilot edits the entry, but leaves the landing open
    w.host.log[0].setPilotName(u"A. Pilot"_s);
    w.host.log[0].setComments(u"edited"_s);
    w.session->storeUnsavedFlights();

    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].pilotName(), u"A. Pilot"_s);
    QCOMPARE(w.host.log[0].comments(), u"edited"_s);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].arrivalICAO(), u"EDTF"_s);
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
}


void tst_FlightSession::unsavedFlightWhoseTrackIsGoneIsStoredWithoutTrack()
{
    World w;
    w.takeOff();
    w.host.refuseWrites = true;
    w.land(1200);
    w.host.refuseWrites = false;

    QVERIFY(QFile::remove(w.dir.path() + u"/tracks/track_20260601_100010.igc"_s));
    w.session->storeUnsavedFlights();

    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QVERIFY(w.host.log[0].trackFile().isEmpty());
}


void tst_FlightSession::unsavedFlightsFileWithoutFlightsIsRemoved()
{
    World w;
    {
        QFile file(w.unsavedFlightsFile());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("this is not a flight log");
    }
    w.restart();
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));
    QVERIFY(w.host.log.isEmpty());
}


void tst_FlightSession::flightIsResumedAfterRestart()
{
    World w;
    w.takeOff();
    w.fix(200, 100, 3000, 15000);
    const auto uuid = w.session->flightInProgress();

    // The app ends and starts again. The note was last written at the
    // takeoff, five minutes before the restart: in this test, no timer
    // writes it once a minute.
    w.host.now = at(330);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QCOMPARE(w.session->flightInProgress(), uuid);
    QCOMPARE(w.events, QStringList {u"state InFlight"_s}); // no second takeoff
    QCOMPARE(w.host.log.size(), 1);

    // The recorder has the track so far, and the note is written anew
    QCOMPARE(w.recorder->trackGeoPath().path().size(), 3);
    QCOMPARE(QUuid::fromString(w.note()[u"uuid"_s].toString()), uuid);
    QCOMPARE(QDateTime::fromString(w.note()[u"lastSeen"_s].toString(), Qt::ISODate), at(330));

    // The flight goes on and ends as usual, in the same entry and the same
    // track file
    w.fix(400, 100, 3000, 10000);
    w.land(1200);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].uuid(), uuid);
    QCOMPARE(w.host.log[0].startTime(), at(10));
    QCOMPARE(w.host.log[0].landingTime(), at(1200));
    QCOMPARE(w.host.log[0].landingCount(), 1);
    QCOMPARE(w.trackFiles(), QStringList {u"track_20260601_100010.igc"_s});
    QCOMPARE(w.host.log[0].trackFile(), u"track_20260601_100010.igc"_s);
    QCOMPARE(w.pointsInTrackFile(w.host.log[0].trackFile()), 8);
    QVERIFY(!QFile::exists(w.noteFile()));
}


void tst_FlightSession::resumedFlightKeepsItsTouchAndGoes()
{
    World w;
    w.takeOff();
    w.touchAndGo(240);
    w.host.now = at(300);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::InFlight);
    w.land(500);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.host.log[0].landingCount(), 2);
}


void tst_FlightSession::flightIsNotResumedAfterTenMinutes()
{
    World w;
    w.takeOff();
    const auto uuid = w.session->flightInProgress();

    // Just within the limit, counted from the last note
    w.host.now = at(30 + FlightSession::resumeWindowS);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QCOMPARE(w.session->flightInProgress(), uuid);

    // Beyond the limit. The resume above has written the note anew.
    w.host.now = at(30 + 2 * FlightSession::resumeWindowS + 1);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.events.isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));

    // The entry stays without landing, for the pilot to complete
    QCOMPARE(w.host.log.size(), 1);
    QVERIFY(!w.host.log[0].landingTime().isValid());

    // A note from the future is not trusted either
    World w2;
    w2.takeOff();
    w2.host.now = at(0);
    w2.restart();
    QCOMPARE(w2.state(), FlightDetector::Idle);
    QVERIFY(!QFile::exists(w2.noteFile()));
}


void tst_FlightSession::flightIsNotResumedIfDetectionIsOff()
{
    World w;
    w.takeOff();
    w.host.detection = false;
    w.host.now = at(60);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(!QFile::exists(w.noteFile()));
}


void tst_FlightSession::flightIsNotResumedIfItIsNotInTheLog()
{
    // For instance: the flight could not be stored at takeoff
    World w;
    w.host.refuseWrites = true;
    w.takeOff();
    QVERIFY(QFile::exists(w.noteFile()));
    w.host.refuseWrites = false;
    w.host.now = at(60);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.host.log.isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));
}


void tst_FlightSession::flightIsNotResumedIfItHasALandingTime()
{
    World w;
    w.takeOff();
    w.host.log[0].setLandingTime(at(40));
    w.host.now = at(60);
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QCOMPARE(w.host.log[0].landingTime(), at(40));
}


void tst_FlightSession::damagedNoteIsIgnored()
{
    World w;
    {
        QFile file(w.noteFile());
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("{\"uuid\": \"not a uuid\", \"lastSe");
    }
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(!QFile::exists(w.noteFile()));
}


void tst_FlightSession::removedFlightInProgressIsGivenUp()
{
    World w;
    w.takeOff();
    w.fix(600, 100, 3000, 15000);
    const auto uuid = w.session->flightInProgress();
    const auto trackFile = w.host.log[0].trackFile();

    // What FlightLog does when the pilot deletes the flight
    w.host.log.clear();
    w.events.clear();
    w.session->giveUpFlight(uuid);

    QCOMPARE(w.state(), FlightDetector::Idle);
    QCOMPARE(w.events, QStringList {u"state Idle"_s}); // no landing
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));

    // The track file is left to the host
    QCOMPARE(w.trackFiles(), QStringList {trackFile});

    // The flight does not come back: not with further fixes in the air, not
    // with the landing, and not after a restart
    w.fix(700, 100, 3000, 15000);
    w.land(1200);
    w.session->endFlight(at(1300), EDTF.coordinate);
    QVERIFY(w.host.log.isEmpty());
    w.restart();
    QCOMPARE(w.state(), FlightDetector::Idle);
    QVERIFY(w.host.log.isEmpty());
    QCOMPARE(w.pointsInTrackFile(trackFile), 3);
}


void tst_FlightSession::removingAnotherFlightDoesNotEndTheFlightInProgress()
{
    World w;
    w.takeOff();
    w.land(600);
    const auto first = w.host.log[0].uuid();
    w.takeOff(1000);
    const auto second = w.session->flightInProgress();

    w.session->giveUpFlight(first);
    w.session->giveUpFlight(QUuid::createUuid());
    w.session->giveUpFlight({});
    QCOMPARE(w.state(), FlightDetector::InFlight);
    QCOMPARE(w.session->flightInProgress(), second);
    QVERIFY(QFile::exists(w.noteFile()));

    w.land(1600);
    QCOMPARE(w.host.log.size(), 2);
    QCOMPARE(w.host.log[1].uuid(), second);
    QCOMPARE(w.host.log[1].landingTime(), at(1600));
}


void tst_FlightSession::removedUnsavedFlightIsGivenUp()
{
    World w;
    w.takeOff();
    const auto uuid = w.session->flightInProgress();
    w.host.refuseWrites = true;
    w.land(1200);
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    w.host.refuseWrites = false;

    // The pilot deletes the entry that was stored at takeoff
    w.host.log.clear();
    w.session->giveUpFlight(uuid);
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));

    // The flight does not come back
    w.session->storeUnsavedFlights();
    QVERIFY(w.host.log.isEmpty());
    w.restart();
    QVERIFY(w.host.log.isEmpty());

    // The track file is left to the host
    QCOMPARE(w.trackFiles().size(), 1);
}


void tst_FlightSession::clearedLogGivesUpAllFlights()
{
    // One flight is waiting to be stored, and the next one is in progress
    World w;
    w.host.refuseWrites = true;
    w.takeOff();
    w.land(600);
    QCOMPARE(w.session->unsavedFlights().size(), 1);
    w.host.refuseWrites = false;
    w.takeOff(1000);
    QCOMPARE(w.host.log.size(), 1);
    QCOMPARE(w.trackFiles().size(), 2);
    const auto trackOfFlightInProgress = w.host.log[0].trackFile();

    // What FlightLog does when the pilot clears the log
    w.host.log.clear();
    w.events.clear();
    w.session->giveUpAllFlights();

    QCOMPARE(w.state(), FlightDetector::Idle);
    QCOMPARE(w.events, QStringList {u"state Idle"_s});
    QVERIFY(w.session->flightInProgress().isNull());
    QVERIFY(w.session->unsavedFlights().isEmpty());
    QVERIFY(w.recorder->trackGeoPath().isEmpty());
    QVERIFY(!QFile::exists(w.noteFile()));
    QVERIFY(!QFile::exists(w.unsavedFlightsFile()));

    // The track of the flight that was waiting is deleted, because no entry
    // names it. The track of the flight in progress is left to the host,
    // which has the entry.
    QCOMPARE(w.trackFiles(), QStringList {trackOfFlightInProgress});

    // Nothing comes back
    w.land(1600);
    w.session->storeUnsavedFlights();
    w.restart();
    QVERIFY(w.host.log.isEmpty());
    QCOMPARE(w.state(), FlightDetector::Idle);
}


QTEST_GUILESS_MAIN(tst_FlightSession)
#include "tst_FlightSession.moc"
