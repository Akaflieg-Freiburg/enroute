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

#include "flightlog/FlightLogBackground.h"

#include <chrono>
#include <QGuiApplication>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QPermissions>
#include "platform/PlatformAdaptor.h"
#endif

#ifdef Q_OS_IOS
#include "ios/ObjCAdapter.h"
#endif

#include "GlobalObject.h"
#include "GlobalSettings.h"
#include "flightlog/FlightLog.h"
#include "navigation/Navigator.h"
#include "positioning/PositionProvider.h"

using namespace Qt::Literals::StringLiterals;

// NOTE: the texts in this file are translated in the context of FlightLog,
// where this code comes from and where the translations are. Use
// FlightLog::tr(), not tr().

namespace {

// True if the flight is to be monitored while the app is in the background,
// that is, while flight recording is on.
// Everything in this file that keeps the app or its position data running in
// the background, or that warns about it, reads this function.
[[maybe_unused]] auto backgroundMonitoringWanted() -> bool
{
    return GlobalObject::globalSettings()->autoFlightDetection();
}

// Monitoring in the background is paused when the app has been in the
// background for this long without a flight in progress. On Android, the
// foreground service keeps the processor and the satellite receiver awake, on
// iOS the location updates in the background keep the app running; without
// limit, either would drain the battery of a device that is put away after
// the flight with the switch left on. The limit is a compromise: a takeoff is
// missed if the app has not been in front for longer than this before the
// takeoff. Two hours cover a fuel stop, a meal at the airfield and the usual
// wait at a glider launch.
constexpr std::chrono::hours backgroundLimit {2};

#ifdef Q_OS_IOS
// Identifier of the notification that tells the pilot of a pause
auto pausedNotificationId() -> QString
{
    return u"flightMonitoringPaused"_s;
}
#endif

} // namespace

#ifdef Q_OS_ANDROID
namespace {

// Notification IDs — must match FlightLogService.NOTIFICATION_ID_* Java constants.
constexpr jint NOTIFICATION_ID_NO_GPS = 1004;
constexpr jint NOTIFICATION_ID_PAUSED = 1005;

// Post a notification. All notifications of the app are without sound, see
// FlightLogService.createNotificationChannel().
void postAndroidNotification(jint id, const QString& title, const QString& message)
{
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        "de/akaflieg_freiburg/enroute/FlightLogService",
        "postNotification",
        "(Landroid/content/Context;ILjava/lang/String;Ljava/lang/String;)V",
        context.object(),
        id,
        QJniObject::fromString(title).object<jstring>(),
        QJniObject::fromString(message).object<jstring>());
}

void cancelAndroidNotification(jint id)
{
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        "de/akaflieg_freiburg/enroute/FlightLogService",
        "cancelNotification",
        "(Landroid/content/Context;I)V",
        context.object(),
        id);
}

// Returns true if the service runs or is starting, false if Android does not
// allow it (no location permission on Android 14+, or app in the background).
bool startFlightLogService()
{
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    auto started = QJniObject::callStaticMethod<jboolean>(
        "de/akaflieg_freiburg/enroute/FlightLogService",
        "start",
        "(Landroid/content/Context;)Z",
        context.object());
    return started != 0U;
}

void stopFlightLogService()
{
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject::callStaticMethod<void>(
        "de/akaflieg_freiburg/enroute/FlightLogService",
        "stop",
        "(Landroid/content/Context;)V",
        context.object());
}

} // namespace
#endif


Flightlog::FlightLogBackground::FlightLogBackground(QObject* parent)
    : QObject(parent)
{
}


void Flightlog::FlightLogBackground::initialize()
{
#ifdef Q_OS_IOS
    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::backgroundLocationUnavailable,
            this, [this]() {
                // iOS does not deliver location updates in the background,
                // so there is nothing to pause, see updateBackgroundLocation()
                m_backgroundRunning = false;
                updateBackgroundTimer();
                if (m_unavailableReported) {
                    return;
                }
                m_unavailableReported = true;
                emit backgroundLocationUnavailable(
                    FlightLog::tr("The app may stop recording your flight once it is in the "
                                  "background. Please grant \"Always\" location access to this app in the "
                                  "system Settings."));
            });
    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::backgroundLocationAvailable,
            this, [this]() {
                if (m_askForNotifications) {
                    m_askForNotifications = false;
                    ObjCAdapter::requestNotificationPermission();
                }
            });
#endif

#ifdef Q_OS_ANDROID
    // After a 30-second grace period, post a notification if monitoring in the
    // background is on but still no position data (e.g. GPS disabled, no
    // traffic receiver). Without monitoring in the background, there is no
    // such warning: position data is expected to stop when the app leaves
    // the front, and while the app is in front it shows the missing position
    // by itself.
    m_noGPSTimer.setInterval(30000);
    m_noGPSTimer.setSingleShot(true);
    connect(&m_noGPSTimer, &QTimer::timeout, this, []() {
        if (!backgroundMonitoringWanted()) {
            return;
        }
        if (GlobalObject::positionProvider()->receivingPositionInfo()) {
            return;
        }
        postAndroidNotification(NOTIFICATION_ID_NO_GPS,
            FlightLog::tr("No Position Data"),
            FlightLog::tr("Flight recording is on, but no GPS or traffic receiver data is being received. Enable Location Service."));
    });

    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::receivingPositionInfoChanged,
            this, &FlightLogBackground::onReceivingPositionInfoChanged);

    // Retry starting the foreground service whenever the window regains focus:
    // the user may have granted location access in the meantime, in the
    // startup permission dialog, in our own dialog, or in the system settings.
    // The window focus also covers multi-window mode, where Qt's application
    // state does not change around a dialog.
    connect(GlobalObject::platformAdaptor(), &Platform::PlatformAdaptor_Abstract::windowFocusGained,
            this, [this]() {
                if (backgroundMonitoringWanted()) {
                    updateForegroundService(false);
                }
            });
#endif

    // Pause monitoring when the app has been in the background for long
    // without a flight, see backgroundLimit. This part is the same on Android
    // and iOS. On other platforms nothing runs in the background, so that
    // the timer never starts.
    m_backgroundTimer.setInterval(backgroundLimit);
    m_backgroundTimer.setSingleShot(true);
    connect(&m_backgroundTimer, &QTimer::timeout, this, &FlightLogBackground::pauseInBackground);
    connect(GlobalObject::navigator(), &Navigation::Navigator::flightStatusChanged,
            this, &FlightLogBackground::updateBackgroundTimer);
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        // The app is in front again: end a pause. On Android,
        // windowFocusGained does the same, but is not emitted if another
        // window keeps the focus.
#if defined(Q_OS_ANDROID)
        if ((state == Qt::ApplicationActive) && m_pausedInBackground) {
            updateForegroundService(false);
        }
#elif defined(Q_OS_IOS)
        // Also try again if location access was insufficient: the pilot may
        // have granted it in the Settings app in the meantime.
        if ((state == Qt::ApplicationActive)
            && (m_pausedInBackground || (backgroundMonitoringWanted() && !m_backgroundRunning))) {
            updateBackgroundLocation(false);
        }
#endif
        updateBackgroundTimer();
    });
}


void Flightlog::FlightLogBackground::onSettingChanged([[maybe_unused]] bool userInitiated)
{
#ifdef Q_OS_IOS
    updateBackgroundLocation(userInitiated);
#endif

#ifdef Q_OS_ANDROID
    const bool enabled = backgroundMonitoringWanted();

    updateForegroundService(userInitiated);

    // Manage the "no GPS" warning notification.
    if (enabled && !GlobalObject::positionProvider()->receivingPositionInfo()) {
        // Start grace-period timer — notification fires only if GPS doesn't
        // arrive within 30 seconds (avoids false alarm at startup).
        m_noGPSTimer.start();
    } else {
        // Monitoring in the background disabled or GPS already available:
        // stop any pending timer and cancel an existing notification.
        m_noGPSTimer.stop();
        cancelAndroidNotification(NOTIFICATION_ID_NO_GPS);
    }
#endif
}


void Flightlog::FlightLogBackground::setDetectorIdle(bool idle)
{
    m_detectorIdle = idle;
    updateBackgroundTimer();
}


void Flightlog::FlightLogBackground::updateBackgroundTimer()
{
    const bool inFront = (QGuiApplication::applicationState() == Qt::ApplicationActive);

    // The detector knows only of a flight whose takeoff it has seen. The
    // navigator goes by the ground speed alone and covers the rest.
    const bool flightInProgress = !m_detectorIdle
        || (GlobalObject::navigator()->flightStatus() == Navigation::Navigator::Flight);
    if (!m_backgroundRunning || flightInProgress || inFront) {
        m_backgroundTimer.stop();
        return;
    }
    if (!m_backgroundTimer.isActive()) {
        m_backgroundTimer.start();
    }
}


void Flightlog::FlightLogBackground::pauseInBackground()
{
    if (!m_backgroundRunning) {
        return;
    }

    // A timer whose time has come while the app was suspended fires when the
    // app wakes up, possibly before the change of the application state has
    // stopped it. The app is in front then, and there is nothing to pause.
    if (QGuiApplication::applicationState() == Qt::ApplicationActive) {
        return;
    }

    [[maybe_unused]] const auto title = FlightLog::tr("Flight Recording Paused");
    [[maybe_unused]] const auto text = FlightLog::tr("Open the app to resume flight recording.");

#if defined(Q_OS_ANDROID)
    stopFlightLogService();
    GlobalObject::positionProvider()->setBackgroundUpdates(u"flightlog"_s, false);

    // Without the service, Android delivers hardly any position data to an
    // app in the background. That is no reason to warn now.
    m_noGPSTimer.stop();
    cancelAndroidNotification(NOTIFICATION_ID_NO_GPS);

    postAndroidNotification(NOTIFICATION_ID_PAUSED, title, text);
#elif defined(Q_OS_IOS)
    // Without location updates in the background, iOS suspends the app. The
    // notification is posted first, while the app still runs.
    ObjCAdapter::postNotification(pausedNotificationId(), title, text);
    GlobalObject::positionProvider()->setBackgroundUpdates(u"flightlog"_s, false);
#endif

    m_backgroundRunning = false;
    m_pausedInBackground = true;
}


#ifdef Q_OS_IOS
void Flightlog::FlightLogBackground::updateBackgroundLocation(bool userInitiated)
{
    // This method runs when the app is in front: at startup, when the user
    // changes the setting, and when the app comes to the front after a pause.
    // That ends a pause.
    if (m_pausedInBackground) {
        m_pausedInBackground = false;
        ObjCAdapter::cancelNotification(pausedNotificationId());
    }

    const bool wanted = backgroundMonitoringWanted();

    // The notification that tells the pilot of a pause needs permission. Ask
    // when the pilot switches monitoring on: iOS shows its dialog only while
    // the app is in front, and only once. Without the permission, a pause
    // goes unannounced.
    if (userInitiated) {
        m_unavailableReported = false;
        m_askForNotifications = wanted;
    }

    // If iOS does not allow location updates in the background, the position
    // provider emits backgroundLocationUnavailable(), either from within
    // setBackgroundUpdates() or after the user has declined. The handler in
    // initialize() then clears m_backgroundRunning, so set the flag first.
    m_backgroundRunning = wanted;
    GlobalObject::positionProvider()->setBackgroundUpdates(u"flightlog"_s, wanted, userInitiated);
    updateBackgroundTimer();
}
#endif


#ifdef Q_OS_ANDROID
void Flightlog::FlightLogBackground::updateForegroundService(bool userInitiated)
{
    // This method runs when the app is in front: at startup, when the window
    // regains focus and when the user changes the setting. That ends a pause.
    if (m_pausedInBackground) {
        m_pausedInBackground = false;
        cancelAndroidNotification(NOTIFICATION_ID_PAUSED);
        if (backgroundMonitoringWanted()
            && !GlobalObject::positionProvider()->receivingPositionInfo()) {
            m_noGPSTimer.start();
        }
    }

    if (!backgroundMonitoringWanted()) {
        if (m_backgroundRunning) {
            stopFlightLogService();
            m_backgroundRunning = false;
        }
        GlobalObject::positionProvider()->setBackgroundUpdates(u"flightlog"_s, false);
        updateBackgroundTimer();
        return;
    }

    // FlightLogService.start() decides whether Android allows the service.
    // If the service already runs, it at most posts the notification again.
    m_backgroundRunning = startFlightLogService();

    // Without this, the position provider stops satellite positioning while
    // the app is in the background. Without the service, there is no point in
    // positioning there.
    GlobalObject::positionProvider()->setBackgroundUpdates(u"flightlog"_s, m_backgroundRunning);
    updateBackgroundTimer();
    if (m_backgroundRunning) {
        // Location access may have been granted just now, outside the QML
        // LocationPermission object, whose status change would otherwise
        // restart satellite positioning. startUpdates() is idempotent.
        GlobalObject::positionProvider()->startUpdates();
        return;
    }

    // Startup and focus changes stay silent; see initialize().
    if (!userInitiated) {
        return;
    }

    // The user just switched monitoring in the background on, but Android
    // does not allow the service, typically because location permission is
    // missing. Ask for it.
    // Use the same settings as the QML LocationPermission in Global.qml.
    // Decide by the outcome of start(), not by the status Qt reports: Qt
    // reports "approximate only" as denied for a precise request, but
    // approximate location suffices for the service.
    QLocationPermission permission;
    permission.setAccuracy(QLocationPermission::Precise);
    permission.setAvailability(QLocationPermission::WhenInUse);
    qApp->requestPermission(permission, this, [this]() {
        if (!backgroundMonitoringWanted()) {
            return;
        }
        updateForegroundService(false);
        if (!m_backgroundRunning) {
            emit backgroundLocationUnavailable(
                FlightLog::tr("Recording your flight in the background needs access to the "
                   "device location. Please grant location access to this app in the "
                   "system settings."));
        }
    });
}


void Flightlog::FlightLogBackground::onReceivingPositionInfoChanged(bool receiving)
{
    if (receiving) {
        // Position arrived — stop the timer and clear any existing warning.
        m_noGPSTimer.stop();
        cancelAndroidNotification(NOTIFICATION_ID_NO_GPS);
    } else {
        // Position lost — start the grace-period timer if monitoring in the
        // background is on. Not while monitoring is paused in the background:
        // position data is expected to stop then.
        if (backgroundMonitoringWanted() && !m_pausedInBackground) {
            m_noGPSTimer.start();
        }
    }
}
#endif
