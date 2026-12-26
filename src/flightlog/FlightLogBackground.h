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

/*! \brief Automatic flight detection while the app is in the background
 *
 *  Automatic flight detection can go on while the pilot uses another app or
 *  has switched the screen off. What that takes depends on the platform, and
 *  this class holds all of it, for FlightLog.
 *
 *  Two settings decide whether flights are detected in the background:
 *  GlobalSettings::autoFlightDetection and
 *  GlobalSettings::backgroundFlightDetection. Both have to be on. "Detection
 *  in the background is on" means just that below. If only
 *  autoFlightDetection is on, flights are detected while the app is in front,
 *  and this class does nothing.
 *
 *  - **Android**: While detection in the background is on, the foreground
 *    service FlightLogService keeps the app running. Starting the service
 *    needs location access, which this class requests when the user switches
 *    detection in the background on. A notification warns when it is on but
 *    no position data arrives. The service keeps the processor and the
 *    satellite receiver awake, which costs battery. This class therefore
 *    stops it when the app has been in the background for two hours without
 *    a flight in progress, and tells the pilot with a notification. Detection
 *    is paused from then on, and goes on when the pilot opens the app. The
 *    service is never stopped during a flight, unless the pilot switches
 *    detection in the background off.
 *  - **iOS**: While detection in the background is on, the position provider
 *    delivers location updates in the background.
 *  - **Other platforms**: This class does nothing.
 *
 *  Takeoff and landing are not reported with a notification: the pilot
 *  should not look at the phone then, and the flight log shows the flight
 *  afterwards. Notifications only warn that detection is not working, and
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

    /*! \brief Adjust to the settings for automatic flight detection
     *
     *  Call this when GlobalSettings::autoFlightDetection or
     *  GlobalSettings::backgroundFlightDetection has changed, and once at
     *  startup if automatic flight detection is on. The method reads the
     *  settings from GlobalSettings.
     *
     *  @param userInitiated True if the user has just changed a setting,
     *  false for the persisted settings at startup. Only a user-initiated
     *  change may show a permission dialog.
     */
    void onSettingsChanged(bool userInitiated);

    /*! \brief Tell this class whether the flight detector is idle
     *
     *  Call this whenever the state of the flight detector has changed. On
     *  Android, detection in the background is paused only while the detector
     *  is idle, that is, while no flight and no takeoff is in progress. The
     *  detector is taken to be idle until this method says otherwise.
     *
     *  @param idle True if the detector is in the state FlightDetector::Idle
     */
    void setDetectorIdle(bool idle);

signals:
    /*! \brief Automatic flight detection cannot run in the background
     *
     *  FlightLog forwards this signal as
     *  FlightLog::backgroundLocationUnavailable(), see there.
     *
     *  @param message Human-readable description, suitable for display
     */
    void backgroundLocationUnavailable(const QString& message);

private:
    Q_DISABLE_COPY_MOVE(FlightLogBackground)

#ifdef Q_OS_ANDROID
    // Posted after a grace period when detection in the background is on but
    // no position data is arriving. Cancelled when GPS resumes or detection
    // in the background is disabled.
    void onReceivingPositionInfoChanged(bool receiving);

    // Start or stop the Android foreground service to match the settings.
    // Starting fails without location permission (Android 14+). Then, if
    // userInitiated, request the permission and explain if it is declined;
    // otherwise stay silent and retry when the window regains focus.
    void updateForegroundService(bool userInitiated);

    // Start or stop m_backgroundTimer. The timer runs while the foreground
    // service runs, the detector is idle and the app is not in front. It
    // starts from zero whenever these conditions are met anew, so also after
    // a landing.
    void updateBackgroundTimer();

    // Stop the foreground service because the app has been in the background
    // for long without a flight, and tell the pilot. Detection is paused then,
    // until updateForegroundService() runs again, which it does when the app
    // comes to the front.
    void pauseInBackground();

    // True if the last start of the Android foreground service was accepted
    // and stop() has not been called since. Java (FlightLogService.start())
    // owns the actual running state; this flag only decides whether to stop.
    bool m_foregroundServiceRunning {false};

    // Fires after a grace period to post the "no GPS" notification. Started
    // when detection in the background is enabled with no position data;
    // cancelled when position arrives or detection in the background is
    // disabled.
    QTimer m_noGPSTimer;

    // Last state of the flight detector, see setDetectorIdle()
    bool m_detectorIdle {true};

    // True from pauseInBackground() until the app is in front again
    bool m_pausedInBackground {false};

    // Fires when the app has been in the background for long without a
    // flight, see updateBackgroundTimer()
    QTimer m_backgroundTimer;
#endif
};

} // namespace Flightlog
