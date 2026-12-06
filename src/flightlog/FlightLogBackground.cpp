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

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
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
#include "positioning/PositionProvider.h"

using namespace Qt::Literals::StringLiterals;

// NOTE: the texts in this file are translated in the context of FlightLog,
// where this code comes from and where the translations are. Use
// FlightLog::tr(), not tr().

#ifdef Q_OS_ANDROID
namespace {

// Notification IDs — must match FlightLogService.NOTIFICATION_ID_* Java constants.
constexpr jint NOTIFICATION_ID_EVENT  = 1002;
constexpr jint NOTIFICATION_ID_NO_GPS = 1004;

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
                emit backgroundLocationUnavailable(
                    FlightLog::tr("Automatic flight detection may stop working once the app is in the "
                                  "background. Please grant \"Always\" location access to this app in the "
                                  "system Settings."));
            });
#endif

#ifdef Q_OS_ANDROID
    // After a 30-second grace period, post a notification if auto-detection is
    // on but still no position data (e.g. GPS disabled, no traffic receiver).
    m_noGPSTimer.setInterval(30000);
    m_noGPSTimer.setSingleShot(true);
    connect(&m_noGPSTimer, &QTimer::timeout, this, []() {
        if (!GlobalObject::globalSettings()->autoFlightDetection()) {
            return;
        }
        if (GlobalObject::positionProvider()->receivingPositionInfo()) {
            return;
        }
        postAndroidNotification(NOTIFICATION_ID_NO_GPS,
            FlightLog::tr("No Position Data"),
            FlightLog::tr("Automatic flight detection is active but no GPS or traffic receiver data is being received. Enable Location Service."));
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
                if (GlobalObject::globalSettings()->autoFlightDetection()) {
                    updateForegroundService(false);
                }
            });
#endif
}


void Flightlog::FlightLogBackground::onAutoFlightDetectionChanged([[maybe_unused]] bool userInitiated)
{
#ifdef Q_OS_IOS
    // Request local notification permission when the user first enables
    // automatic flight detection. The system shows the dialog at most once;
    // subsequent calls are no-ops if permission was already granted or denied.
    if (GlobalObject::globalSettings()->autoFlightDetection()) {
        ObjCAdapter::requestNotificationPermission();
    }
    GlobalObject::positionProvider()->setBackgroundUpdates(
        u"flightlog"_s,
        GlobalObject::globalSettings()->autoFlightDetection());
#endif

#ifdef Q_OS_ANDROID
    bool enabled = GlobalObject::globalSettings()->autoFlightDetection();

    updateForegroundService(userInitiated);

    // Manage the "no GPS" warning notification.
    if (enabled && !GlobalObject::positionProvider()->receivingPositionInfo()) {
        // Start grace-period timer — notification fires only if GPS doesn't
        // arrive within 30 seconds (avoids false alarm at startup).
        m_noGPSTimer.start();
    } else {
        // Detection disabled or GPS already available: stop any pending timer
        // and cancel an existing notification.
        m_noGPSTimer.stop();
        cancelAndroidNotification(NOTIFICATION_ID_NO_GPS);
    }
#endif
}


void Flightlog::FlightLogBackground::notifyTakeoff([[maybe_unused]] const QString& departureICAO, [[maybe_unused]] const QString& time)
{
#ifdef Q_OS_ANDROID
    // Post a notification with sound so the pilot knows takeoff was detected,
    // even if the app is in the background.
    auto title = FlightLog::tr("Takeoff Detected");
    auto message = FlightLog::tr("Departed %1 at %2 UTC").arg(
        departureICAO.isEmpty() ? FlightLog::tr("unknown") : departureICAO,
        time);
    postAndroidNotification(NOTIFICATION_ID_EVENT, title, message);
#endif

#ifdef Q_OS_IOS
    ObjCAdapter::postNotification(
        FlightLog::tr("Takeoff Detected"),
        FlightLog::tr("Departed %1 at %2 UTC").arg(
            departureICAO.isEmpty() ? FlightLog::tr("unknown") : departureICAO,
            time));
#endif
}


void Flightlog::FlightLogBackground::notifyLanding([[maybe_unused]] const QString& arrivalICAO, [[maybe_unused]] const QString& time)
{
#ifdef Q_OS_ANDROID
    // Post a notification with sound so the pilot knows landing was detected.
    auto title = FlightLog::tr("Landing Detected");
    auto message = FlightLog::tr("Landed %1 at %2 UTC").arg(
        arrivalICAO.isEmpty() ? FlightLog::tr("unknown") : arrivalICAO,
        time);
    postAndroidNotification(NOTIFICATION_ID_EVENT, title, message);
#endif

#ifdef Q_OS_IOS
    ObjCAdapter::postNotification(
        FlightLog::tr("Landing Detected"),
        FlightLog::tr("Landed %1 at %2 UTC").arg(
            arrivalICAO.isEmpty() ? FlightLog::tr("unknown") : arrivalICAO,
            time));
#endif
}


#ifdef Q_OS_ANDROID
void Flightlog::FlightLogBackground::updateForegroundService(bool userInitiated)
{
    if (!GlobalObject::globalSettings()->autoFlightDetection()) {
        if (m_foregroundServiceRunning) {
            stopFlightLogService();
            m_foregroundServiceRunning = false;
        }
        return;
    }

    // FlightLogService.start() decides whether Android allows the service.
    // It returns at once if the service already runs.
    m_foregroundServiceRunning = startFlightLogService();
    if (m_foregroundServiceRunning) {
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

    // The user just switched detection on, but Android does not allow the
    // service, typically because location permission is missing. Ask for it.
    // Use the same settings as the QML LocationPermission in Global.qml.
    // Decide by the outcome of start(), not by the status Qt reports: Qt
    // reports "approximate only" as denied for a precise request, but
    // approximate location suffices for the service.
    QLocationPermission permission;
    permission.setAccuracy(QLocationPermission::Precise);
    permission.setAvailability(QLocationPermission::WhenInUse);
    qApp->requestPermission(permission, this, [this]() {
        if (!GlobalObject::globalSettings()->autoFlightDetection()) {
            return;
        }
        updateForegroundService(false);
        if (!m_foregroundServiceRunning) {
            emit backgroundLocationUnavailable(
                FlightLog::tr("Automatic flight detection needs access to the device location "
                   "to keep running while the app is in the background. Please grant "
                   "location access to this app in the system settings."));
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
        // Position lost — start the grace-period timer if auto-detection is on.
        if (GlobalObject::globalSettings()->autoFlightDetection()) {
            m_noGPSTimer.start();
        }
    }
}
#endif
