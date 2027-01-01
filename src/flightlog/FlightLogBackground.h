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
#include <QTimer>

namespace Flightlog {

/*! \brief Monitoring of the flight while the app is in the background
 *
 *  The app can go on working while the pilot uses another app or has
 *  switched the screen off. Whatever it does with position data then goes
 *  on: automatic flight detection, the recording of tracks, warnings, voice
 *  notifications. What that takes depends on the platform, and this class
 *  holds all of it, for FlightLog.
 *
 *  One setting decides: GlobalSettings::autoFlightDetection. The pilot
 *  switches it on and off with "Start" and "Stop" in the main menu. While it
 *  is off, this class does nothing, and the app works only while it is in
 *  front.
 *
 *  While the app is suspended, the position provider stops satellite
 *  positioning unless it was asked to go on, see
 *  Positioning::PositionProvider::setBackgroundUpdates(). This class asks for
 *  that on Android and iOS as long as it keeps the app running.
 *
 *  - **Android**: While the setting is on, the foreground service
 *    FlightLogService keeps the app running. Starting the service needs
 *    location access, which this class requests when the user switches the
 *    setting on. A notification warns when it is on but no position data
 *    arrives. The service keeps the processor and the satellite receiver
 *    awake, which costs battery. This class therefore stops it when the app
 *    has been in the background for two hours without a flight in progress,
 *    and tells the pilot with a notification. Monitoring is paused from then
 *    on, and goes on when the pilot opens the app. The service is never
 *    stopped during a flight, unless the pilot switches the setting off. A
 *    flight is in progress while the flight detector is not idle, or while
 *    Navigation::Navigator reports the status Flight. The second test covers
 *    flights whose takeoff was not detected.
 *  - **iOS**: While the setting is on, the position provider delivers
 *    location updates in the background, which keeps the app running. That
 *    costs battery as well, so the same pause applies: after two hours in
 *    the background without a flight in progress, this class releases the
 *    location updates and tells the pilot with a notification, and takes
 *    them up again when the pilot opens the app. The notification needs a
 *    permission, which this class requests when the user switches the
 *    setting on. Without it, the pause goes unannounced.
 *  - **Other platforms**: This class does nothing.
 *
 *  Takeoff and landing are not reported with a notification: the pilot
 *  should not look at the phone then, and the flight log shows the flight
 *  afterwards. Notifications only warn that monitoring is not working, and
 *  on Android they are without sound.
 *
 *  The texts of this class are translated in the context of FlightLog, where
 *  they come from.
 */
class FlightLogBackground : public QObject
{
    Q_OBJECT

public:
    /*! \brief Standard constructor
     *
     *  The constructor does not use other parts of the app, so that FlightLog
     *  can create this object in its own constructor. Call initialize()
     *  before anything else.
     *
     *  @param parent The standard QObject parent pointer
     */
    explicit FlightLogBackground(QObject* parent = nullptr);

    /*! \brief Standard destructor */
    ~FlightLogBackground() override = default;

    /*! \brief Connect to the position provider and the platform adaptor
     *
     *  Call this once, from FlightLog::deferredInitialization().
     */
    void initialize();

    /*! \brief Adjust to the setting for monitoring in the background
     *
     *  Call this when GlobalSettings::autoFlightDetection has changed,
     *  and once at startup if it is on. The method reads the setting from
     *  GlobalSettings.
     *
     *  @param userInitiated True if the user has just changed the setting,
     *  false for the persisted setting at startup. Only a user-initiated
     *  change may show a permission dialog.
     */
    void onSettingChanged(bool userInitiated);

    /*! \brief Tell this class whether the flight detector is idle
     *
     *  Call this whenever the state of the flight detector has changed.
     *  Monitoring in the background is paused only while the
     *  detector is idle, that is, while no flight and no takeoff is in
     *  progress, and while Navigation::Navigator does not report a flight
     *  either. The detector is taken to be idle until this method says
     *  otherwise.
     *
     *  @param idle True if the detector is in the state FlightDetector::Idle
     */
    void setDetectorIdle(bool idle);

signals:
    /*! \brief The flight cannot be monitored in the background
     *
     *  FlightLog forwards this signal as
     *  FlightLog::backgroundLocationUnavailable(), see there.
     *
     *  @param message Human-readable description, suitable for display
     */
    void backgroundLocationUnavailable(const QString& message);

private:
    Q_DISABLE_COPY_MOVE(FlightLogBackground)

    // Start or stop m_backgroundTimer. The timer runs while the app runs in
    // the background (m_backgroundRunning), no flight is in progress and the
    // app is not in front. It starts from zero whenever these conditions are
    // met anew, so also after a landing.
    void updateBackgroundTimer();

    // Stop what keeps the app running in the background, because the app has
    // been there for long without a flight, and tell the pilot. Monitoring
    // is paused then, until the app comes to the front: then
    // updateForegroundService() runs on Android, and
    // updateBackgroundLocation() on iOS.
    void pauseInBackground();

    // True while the platform keeps the app running in the background.
    // Android: the last start of the foreground service was accepted and
    // stop() has not been called since. Java (FlightLogService.start()) owns
    // the actual running state; this flag only decides whether to stop. iOS:
    // location updates in the background were requested, and iOS allows
    // them. Other platforms: always false.
    bool m_backgroundRunning {false};

    // Last state of the flight detector, see setDetectorIdle()
    bool m_detectorIdle {true};

    // True from pauseInBackground() until the app is in front again
    bool m_pausedInBackground {false};

    // Fires when the app has been in the background for long without a
    // flight, see updateBackgroundTimer()
    QTimer m_backgroundTimer;

#ifdef Q_OS_ANDROID
    // Posted after a grace period when monitoring in the background is on but
    // no position data is arriving. Cancelled when GPS resumes or monitoring
    // in the background is disabled.
    void onReceivingPositionInfoChanged(bool receiving);

    // Start or stop the Android foreground service to match the setting.
    // Starting fails without location permission (Android 14+). Then, if
    // userInitiated, request the permission and explain if it is declined;
    // otherwise stay silent and retry when the window regains focus.
    void updateForegroundService(bool userInitiated);

    // Fires after a grace period to post the "no GPS" notification. Started
    // when monitoring in the background is enabled with no position data;
    // cancelled when position arrives or monitoring in the background is
    // disabled.
    QTimer m_noGPSTimer;
#endif

#ifdef Q_OS_IOS
    // Request or release location updates in the background to match the
    // setting. If userInitiated, also ask for the permission to show
    // notifications, which the notification of a pause needs, and for "Always"
    // location access if it is missing.
    void updateBackgroundLocation(bool userInitiated);

    // True if the permission to show notifications is to be requested once
    // location updates in the background are active. Two dialogs at the same
    // time would make it impossible to tell which one the pilot has answered,
    // and without location updates there is no pause to tell about.
    bool m_askForNotifications {false};

    // True once the pilot was told that location access is insufficient.
    // Reset when the pilot switches the setting on, so that there is one
    // message per attempt.
    bool m_unavailableReported {false};
#endif
};

} // namespace Flightlog
