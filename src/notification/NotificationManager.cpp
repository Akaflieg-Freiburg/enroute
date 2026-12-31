/***************************************************************************
 *   Copyright (C) 2023-2025 by Stefan Kebekus                             *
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

#include <QCoreApplication>
#include <QQmlEngine>
#include <QSettings>
#include <QStandardPaths>
#include <QtConcurrent>

#include "GlobalObject.h"
#include "GlobalSettings.h"
#include "dataManagement/DataManager.h"
#include "geomaps/GeoMapProvider.h"
#include "geomaps/WaypointLibrary.h"
#include "navigation/Navigator.h"
#include "notification/NotificationManager.h"
#include "notification/Notification_DataUpdateAvailable.h"
#include "notification/Notification_OversizedMap.h"
#include "platform/PlatformAdaptor.h"
#include "positioning/PositionProvider.h"
#include "traffic/TrafficDataProvider.h"
#include <chrono>

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;


//
// Constructors and destructors
//

Notifications::NotificationManager::NotificationManager(QObject *parent) : GlobalObject(parent)
{
    // Test: uncomment next line to get a text notification
    // QTimer::singleShot(3s, this, &Notifications::NotificationManager::addTestNotification);
}

void Notifications::NotificationManager::deferredInitialization()
{
#if defined(Q_OS_LINUX) and not defined(Q_OS_ANDROID)
    // Under Linux, the constructor of QTextToSpeech is extremely slow. For that
    // reason we run the constructor in a separate thread. Everything that
    // touches this object, the member m_speaker or the QML engine happens in
    // the continuation, which runs in the GUI thread.
    m_speakerFuture = QtConcurrent::run(&NotificationManager::createSpeaker, thread());
    (void)m_speakerFuture.then(this, [this](QTextToSpeech* speaker) { adoptSpeaker(speaker); });
#else
    // On other operating systems, we construct the QTextToSpeech object
    // directly.
    //
    // Note: under Android, QTextToSpeech MUST be created in the GUI thread
    adoptSpeaker(createSpeaker(thread()));
#endif


    m_speechBreakTimer.setInterval(1s);
    m_speechBreakTimer.setSingleShot(true);
    connect(&m_speechBreakTimer, &QTimer::timeout, this, &Notifications::NotificationManager::speakNext);

    connect(GlobalObject::trafficDataProvider(), &Traffic::TrafficDataProvider::trafficReceiverRuntimeErrorChanged,
            this, &Notifications::NotificationManager::onTrafficReceiverRuntimeError);
    connect(GlobalObject::trafficDataProvider(), &Traffic::TrafficDataProvider::trafficReceiverSelfTestErrorChanged,
            this, &Notifications::NotificationManager::onTrafficReceiverSelfTestError);
    connect(GlobalObject::positionProvider(), &Positioning::PositionProvider::pressureAltitudeImplausibleChanged,
            this, &Notifications::NotificationManager::onPressureAltitudeImplausible);

    // Maps and Data
    connect(GlobalObject::dataManager()->mapsAndData(), &DataManagement::Downloadable_Abstract::updateSizeChanged,
            this, &Notifications::NotificationManager::onMapAndDataUpdateSizeChanged);
    connect(&mapsAndDataNotificationTimer, &QTimer::timeout,
            this, &Notifications::NotificationManager::onMapAndDataUpdateSizeChanged);

    mapsAndDataNotificationTimer.setInterval(11min);
    mapsAndDataNotificationTimer.setSingleShot(true);

    onMapAndDataUpdateSizeChanged();

    // Oversized aviation maps
    connect(GlobalObject::geoMapProvider(), &GeoMaps::GeoMapProvider::oversizedMapsChanged,
            this, &Notifications::NotificationManager::onOversizedMapsChanged);
    onOversizedMapsChanged();

    // Waypoint library. It is loaded only once, so there is nothing to watch.
    notifyWaypointLibraryLoadError();
}



//
// Getter Methods
//

Notifications::Notification* Notifications::NotificationManager::currentVisualNotification() const
{
    if (!m_visualNotifications.isEmpty())
    {
        return m_visualNotifications[0];
    }
    return nullptr;
}


//
// Methods
//


void Notifications::NotificationManager::addTestNotification()
{
    auto* notification = new Notifications::Notification(tr("Test notification"), Notifications::Notification::Warning);
    notification->setText(u"Lorem ipsum dolor sit amet, consectetur adipiscing elit, sed do eiusmod tempor incididunt ut labore et dolore magna aliqua."_s);
    connect(GlobalObject::dataManager()->mapsAndData(), &DataManagement::Downloadable_MultiFile::downloadingChanged, notification, &QObject::deleteLater);
    addNotification(notification);
}

void Notifications::NotificationManager::voiceTest()
{
    auto* notification = new Notifications::Notification(tr("This is a test of the speech engine."), Notifications::Notification::Info, this);
    connect(GlobalObject::dataManager()->mapsAndData(), &DataManagement::Downloadable_MultiFile::downloadingChanged, notification, &QObject::deleteLater);
    m_voiceNotifications.append(notification);
    QQmlEngine::setObjectOwnership(notification, QQmlEngine::CppOwnership);
    speakNext();
}

void Notifications::NotificationManager::waitForSpeechEngine()
{
#if defined(Q_OS_LINUX) and not defined(Q_OS_ANDROID)
    m_speakerFuture.waitForFinished();
#endif
}




//
// Private Methods
//

void Notifications::NotificationManager::addNotification(Notifications::Notification* notification)
{
    if (notification == nullptr)
    {
        return;
    }

    // Re-parent the notification
    notification->setParent(this);
    QQmlEngine::setObjectOwnership(notification, QQmlEngine::CppOwnership);

    // Show notification if not already shown
    if (!m_visualNotifications.contains(notification))
    {
        // Wire up
        connect(notification, &Notifications::Notification::destroyed, this, &Notifications::NotificationManager::showNext);

        // Append and update
        m_visualNotifications.append(notification);
        showNext();
    }

    // Speak notification if not already spoken, and if chosen in the settings
    if (!m_voiceNotifications.contains(notification))
    {
        auto vn = GlobalObject::globalSettings()->voiceNotifications();
        if ((vn & notification->importance()) != 0)
        {
            // Append to spoken notification list
            m_voiceNotifications.append(notification);
            speakNext();
        }
    }
}



//
// Members used for visual notifications
//

void Notifications::NotificationManager::showNext()
{
    m_visualNotifications.removeAll(nullptr);
    std::sort(m_visualNotifications.begin(), m_visualNotifications.end(),
              [](const Notification* a, const Notification* b) { if (a->importance() == b->importance()) {return a->reactionTime() < b->reactionTime();} return a->importance() > b->importance(); });

    auto* cur = currentVisualNotification();
    if (currentVisualNotificationCache == cur)
    {
        return;
    }
    currentVisualNotificationCache = cur;
    if (cur != nullptr)
    {
        GlobalObject::platformAdaptor()->vibrateLong();
    }
    emit currentVisualNotificationChanged();
}



//
// Members used for voice notifications
//

void Notifications::NotificationManager::onSpeakerStateChanged(QTextToSpeech::State state)
{
    if (state == QTextToSpeech::Ready)
    {
        setSpeakerLanguage();
        m_speechBreakTimer.start();
    }
    if (state == QTextToSpeech::Error)
    {
        if (m_speaker != nullptr)
        {
            qWarning() << "QTextToSpeech error" << m_speaker->errorReason() << m_speaker->errorString();
        }
        m_speechBreakTimer.start();
    }
}

QTextToSpeech* Notifications::NotificationManager::createSpeaker(QThread* thread)
{
    auto *speaker = new QTextToSpeech();
    speaker->moveToThread(thread);
    return speaker;
}

void Notifications::NotificationManager::adoptSpeaker(QTextToSpeech* speaker)
{
    if (speaker == nullptr)
    {
        return;
    }

    speaker->setParent(this);
    QQmlEngine::setObjectOwnership(speaker, QQmlEngine::CppOwnership);
    m_speaker = speaker;
    setSpeakerLanguage();
    connect(speaker, &QTextToSpeech::stateChanged, this, &Notifications::NotificationManager::onSpeakerStateChanged);
    emit speakerChanged();

    // Say whatever has been queued while the speaker was under construction
    speakNext();
}

void Notifications::NotificationManager::setSpeakerLanguage()
{
    // Under Android, the speaker connects to the speech engine asynchronously
    // and ignores the language until it is ready. In that case,
    // onSpeakerStateChanged() calls this method again.
    if (m_speakerLanguageSet || (m_speaker == nullptr) || (m_speaker->state() != QTextToSpeech::Ready))
    {
        return;
    }
    m_speakerLanguageSet = true;

    // If the voice already speaks the right language, keep it. The language
    // code has no country, so setting it would replace a British voice by an
    // American one.
    const QLocale locale(GlobalObject::platformAdaptor()->language());
    const auto voice = m_speaker->voice();
    if ((voice != QVoice()) && (voice.locale().language() == locale.language()))
    {
        return;
    }
    m_speaker->setLocale(locale);
}

void Notifications::NotificationManager::speakNext()
{
    // Nothing to do while the speaker is under construction. adoptSpeaker()
    // calls this method again once the speaker exists.
    if (m_speaker == nullptr)
    {
        return;
    }


    // At his point, we have a valid speaker object. Make sure that the speaker is ready
    // to speak and that the break between two messages is not running.
    if (m_speaker->state() != QTextToSpeech::Ready)
    {
        return;
    }
    if (m_speechBreakTimer.isActive())
    {
        return;
    }

    // At this point, we have a valid speaker object, and we are at the right moment to say something.

    // Clean the m_spokenNotifications and sort it by importance, most important announcements first
    m_voiceNotifications.removeAll(nullptr);
    std::sort(m_voiceNotifications.begin(), m_voiceNotifications.end(),
              [](const Notification* a, const Notification* b) { if (a->importance() == b->importance()) {return a->reactionTime() < b->reactionTime();} return a->importance() > b->importance(); });

    // If there is nothing to say, then quit
    if (m_voiceNotifications.isEmpty())
    {
        return;
    }

    // Generate text to be spoken.
    auto notification = m_voiceNotifications.takeFirst();
    QStringList textBlocks;
    switch (notification->importance()) {
    case Notifications::Notification::Info:
    case Notifications::Notification::Info_Navigation:
        textBlocks << tr("Info.");
        break;
    case Notifications::Notification::Warning:
    case Notifications::Notification::Warning_Navigation:
        textBlocks << tr("Warning.");
        break;
    case Notifications::Notification::Alert:
        textBlocks << tr("Alert!");
        break;
    }
    if (notification->spokenText().isEmpty())
    {
        textBlocks << notification->title() + ".";
    }
    else
    {
        textBlocks << notification->spokenText();
    }

    // Speak!
    m_speaker->say( textBlocks.join(u" "_s) );
}



//
// Members used to watch other app components, and to generate notifications
// when necessary
//

void Notifications::NotificationManager::onMapAndDataUpdateSizeChanged()
{
    // If there is no update, then we end here.
    if (GlobalObject::dataManager()->mapsAndData()->updateSize() == 0) {
        return;
    }

    // Do not notify when in flight, but ask again in 11min
    if (GlobalObject::navigator()->flightStatus() == Navigation::Navigator::Flight) {
        mapsAndDataNotificationTimer.start();
        return;
    }

    // Check if last notification is less than four hours ago. In that case, do not notify again,
    // and ask again in 11min.
    QSettings settings;
    auto lastGeoMapUpdateNotification = settings.value(QStringLiteral("lastGeoMapUpdateNotification")).toDateTime();
    if (lastGeoMapUpdateNotification.isValid()) {
        auto secsSinceLastNotification = lastGeoMapUpdateNotification.secsTo(QDateTime::currentDateTimeUtc());
        if (secsSinceLastNotification < static_cast<qint64>(4*60*60)) {
            mapsAndDataNotificationTimer.start();
            return;
        }
    }

    // Notify!
    auto* notification = new Notifications::Notification_DataUpdateAvailable(this);
    addNotification(notification);
    settings.setValue(QStringLiteral("lastGeoMapUpdateNotification"), QDateTime::currentDateTimeUtc());
}

void Notifications::NotificationManager::onPressureAltitudeImplausible()
{
    if (!GlobalObject::positionProvider()->pressureAltitudeImplausible())
    {
        return;
    }
    auto* notification = new Notifications::Notification(tr("Inconsistent altitude data"), Notifications::Notification::Warning);
    notification->setText(tr("Pressure altitude and GNSS altitude differ by an unrealistic amount. "
                             "This can happen when the device does not measure static pressure, "
                             "for instance in a pressurized cabin or when a flight simulator is used. "
                             "Barometric altitude data and vertical airspace boundaries are unreliable."));
    connect(GlobalObject::positionProvider(),
            &Positioning::PositionProvider::pressureAltitudeImplausibleChanged,
            notification,
            &QObject::deleteLater);
    addNotification(notification);
}

void Notifications::NotificationManager::onOversizedMapsChanged()
{
    // If there are no oversized maps, then we end here. An existing
    // notification deletes itself in this case.
    if (GlobalObject::geoMapProvider()->oversizedMaps().isEmpty())
    {
        return;
    }

    // If a notification is already shown, then we end here.
    if (!m_oversizedMapNotification.isNull())
    {
        return;
    }

    // Notify!
    m_oversizedMapNotification = new Notifications::Notification_OversizedMap(this);
    addNotification(m_oversizedMapNotification);
}

void Notifications::NotificationManager::notifyWaypointLibraryLoadError()
{
    const auto error = GlobalObject::waypointLibrary()->loadError();
    if (error.isEmpty())
    {
        return;
    }
    auto* notification = new Notifications::Notification(tr("Waypoint library damaged"), Notifications::Notification::Warning);
    notification->setText(error);
    addNotification(notification);
}

void Notifications::NotificationManager::onTrafficReceiverRuntimeError()
{
    auto error = GlobalObject::trafficDataProvider()->trafficReceiverRuntimeError();
    if (error.isEmpty())
    {
        return;
    }
    auto* notification = new Notifications::Notification(tr("Traffic data receiver problem"), Notifications::Notification::Warning);
    connect(GlobalObject::trafficDataProvider(), &Traffic::TrafficDataProvider::trafficReceiverRuntimeErrorChanged, notification, &QObject::deleteLater);
    notification->setText(error);
    notification->setTextBodyAction(Notifications::Notification::OpenTrafficReceiverPage);
    connect(GlobalObject::trafficDataProvider(),
            &Traffic::TrafficDataProvider::trafficReceiverRuntimeErrorChanged,
            notification,
            &Notifications::Notification::deleteLater);
    addNotification(notification);
}

void Notifications::NotificationManager::onTrafficReceiverSelfTestError()
{
    auto error = GlobalObject::trafficDataProvider()->trafficReceiverSelfTestError();
    if (error.isEmpty())
    {
        return;
    }
    auto* notification = new Notifications::Notification(tr("Traffic data receiver self test error"), Notifications::Notification::Warning);
    connect(GlobalObject::trafficDataProvider(), &Traffic::TrafficDataProvider::trafficReceiverSelfTestErrorChanged, notification, &QObject::deleteLater);
    notification->setText(error);
    notification->setTextBodyAction(Notifications::Notification::OpenTrafficReceiverPage);
    connect(GlobalObject::trafficDataProvider(),
            &Traffic::TrafficDataProvider::trafficReceiverSelfTestErrorChanged,
            notification,
            &QObject::deleteLater);
    addNotification(notification);
}
