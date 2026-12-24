/***************************************************************************
 *   Copyright (C) 2019-2025 by Stefan Kebekus                             *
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

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTimeZone>
#include <QTimer>
#include <QTranslator>
#include <QUuid>
#include <chrono>

#include "platform/PlatformAdaptor_Abstract.h"

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_IOS)
#include "GlobalObject.h"
#include "GlobalSettings.h"
#include "Librarian.h"
#include "flightlog/FlightLog.h"
#include "geomaps/GeoMapProvider.h"
#include "geomaps/VACLibrary.h"
#include "geomaps/WaypointLibrary.h"
#include "ios/ObjCAdapter.h"
#include "navigation/Navigator.h"
#include "notam/NOTAMList.h"
#include "notam/NOTAMProvider.h"
#include "platform/FileExchange.h"
#include "platform/PlatformAdaptor.h"
#include "traffic/TrafficDataProvider.h"
#include "traffic/TrafficDataSource_SerialPort.h"
#include "traffic/TrafficDataSource_Simulate.h"
#include "traffic/TrafficFactor_WithPosition.h"

#endif

#include "DemoRunner.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;

DemoRunner::DemoRunner(QObject *parent) : QObject(parent)
{

}


static void delay(std::chrono::milliseconds ms)
{
    QEventLoop loop; // define a new event loop
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}


static QObject* findQQuickItem(const QString &objectName, QQmlApplicationEngine* engine)
{
    foreach (auto rootItem, engine->rootObjects())
    {
        if (rootItem->objectName() == objectName)
        {
            return rootItem;
        }
        auto* objectPtr = rootItem->findChild<QObject*>(objectName);
        if (objectPtr != nullptr)
        {
            return objectPtr;
        }
    }
    return nullptr;
}


#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_IOS)
// Returns the list row (more precisely: the visible item delegate) that shows the
// given text, or a nullptr if there is none.
static QQuickItem* findListRow(QQuickItem* parent, const QString& text)
{
    if ((parent == nullptr) || !parent->isVisible())
    {
        return nullptr;
    }
    if ((parent->metaObject()->indexOfSignal("pressAndHold()") >= 0) && (parent->property("text").toString() == text))
    {
        return parent;
    }
    const auto children = parent->childItems();
    for (auto* child : children)
    {
        if (auto* result = findListRow(child, text))
        {
            return result;
        }
    }
    return nullptr;
}


// Simulates a tap on the list row that shows the given text. Hold the row for
// about a second in order to simulate tap-and-hold.
static void tapListRow(QQuickWindow* window, const QString& text, std::chrono::milliseconds holdTime)
{
    auto* row = findListRow(window->contentItem(), text);
    if (row == nullptr)
    {
        qWarning() << "List row not found:" << text;
        return;
    }
    const auto pos = row->mapToScene(row->boundingRect().center());
    QMouseEvent press(QEvent::MouseButtonPress, pos, window->mapToGlobal(pos), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &press);
    delay(holdTime);
    QMouseEvent release(QEvent::MouseButtonRelease, pos, window->mapToGlobal(pos), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
    QCoreApplication::sendEvent(window, &release);
}


// A serial port connection that looks alive, but does not need any hardware.
class DemoSerialPort : public Traffic::TrafficDataSource_SerialPort
{
public:
    explicit DemoSerialPort(QObject* parent)
        : TrafficDataSource_SerialPort(false, u"FT232R USB UART"_s,
                                       Traffic::ConnectionInfo::Baud19200,
                                       Traffic::ConnectionInfo::OneStop,
                                       Traffic::ConnectionInfo::NoFlowControl,
                                       parent)
    {
        // Use the translation of the base class. This class has no Q_OBJECT macro
        // and therefore no translation context of its own.
        setConnectivityStatus(Traffic::TrafficDataSource_SerialPort::tr("Connected."));
    }

    void connectToTrafficReceiver() override {}
};


// Check that all data required for the screenshots is available. Aviation data is
// loaded asynchronously at startup, so allow some time before giving up. Returns
// an empty string on success and a description of the missing items otherwise.
static QString missingScreenshotRequirements(QQmlApplicationEngine* engine, const QStringList& requiredWaypointIDs, const QString& requiredVAC)
{
    QStringList missingItems;
    for (int attempt = 0; attempt < 30; ++attempt)
    {
        missingItems.clear();
        for (const auto& waypointID : requiredWaypointIDs)
        {
            if (!GlobalObject::geoMapProvider()->findByID(waypointID).isValid())
            {
                missingItems << u"waypoint %1"_s.arg(waypointID);
            }
        }
        if (!requiredVAC.isEmpty())
        {
            auto* vacLibrary = engine->singletonInstance<GeoMaps::VACLibrary*>(u"akaflieg_freiburg.enroute"_s, u"VACLibrary"_s);
            Q_ASSERT(vacLibrary != nullptr);
            const auto vacs = vacLibrary->vacs();
            if (std::none_of(vacs.begin(), vacs.end(), [&requiredVAC](const GeoMaps::VAC& vac) { return vac.name == requiredVAC; }))
            {
                missingItems << u"visual approach chart %1"_s.arg(requiredVAC);
            }
        }
        if (missingItems.isEmpty())
        {
            return {};
        }
        qWarning() << "Waiting for aviation data to become available…";
        delay(1s);
    }
    return u"The following required items are not available: %1."_s.arg(missingItems.join(u", "_s));
}
#endif

void DemoRunner::generateIosScreenshots()
{
    generateScreenshotsForDevices({"ios_Device"}, true);
}

void DemoRunner::generateMacosScreenshots()
{
    generateScreenshotsForDevices({"macos"}, false);
}

void DemoRunner::generateGooglePlayScreenshots()
{
    generateScreenshotsForDevices({"phone", "sevenInch", "tenInch"}, false);
}

void DemoRunner::generateScreenshotsForDevices(const QStringList &devices, bool manual)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS) || defined(Q_OS_IOS)
    Q_ASSERT(m_engine != nullptr);

    emit requestClosePages();

    // Obtain pointers to QML items
    auto* applicationWindow = qobject_cast<QQuickWindow*>(findQQuickItem(QStringLiteral("applicationWindow"), m_engine));
    Q_ASSERT(applicationWindow != nullptr);

    // For consistency, remove all non-canonical data sources
    GlobalObject::trafficDataProvider()->removeDataSources();

    // Check that all data required for the screenshots is available
    const QStringList requiredWaypointIDs = {u"EDDE"_s, u"EDTL"_s, u"EDTY"_s, u"KRH"_s, u"LFSB"_s};
    const QString missingItems = missingScreenshotRequirements(m_engine, requiredWaypointIDs, {});
    if (!missingItems.isEmpty())
    {
        qCritical().noquote() << u"Cannot generate screenshots. %1 Please make sure that up-to-date aviation maps for Germany and France are installed."_s.arg(missingItems);
        QGuiApplication::exit(-1);
        return;
    }

    // Set up traffic simulator
    GlobalObject::globalSettings()->setPositioningByTrafficDataReceiver(true);
    auto* trafficSimulator = new Traffic::TrafficDataSource_Simulate(false, GlobalObject::trafficDataProvider());
    GlobalObject::trafficDataProvider()->addDataSource( trafficSimulator );
    trafficSimulator->connectToTrafficReceiver();
    delay(5s);

    // Set up aircraft
    Navigation::Aircraft acft;
    acft.setName(QStringLiteral("D-EULL"));
    acft.setHorizontalDistanceUnit(Navigation::Aircraft::NauticalMile);
    acft.setVerticalDistanceUnit(Navigation::Aircraft::Feet);
    acft.setFuelConsumptionUnit(Navigation::Aircraft::LiterPerHour);
    acft.setCruiseSpeed(Units::Speed::fromKN(90));
    acft.setDescentSpeed(Units::Speed::fromKN(120));
    acft.setMinimumSpeed(Units::Speed::fromKN(65));
    acft.setFuelConsumption(Units::VolumeFlow::fromLPH(18));
    (void)Librarian::saveAircraft(acft.name(), acft);
    (void)GlobalObject::navigator()->selectAircraft(acft.name());

    // Set up wind
    Weather::Wind wind;
    wind.setDirectionFrom( Units::Angle::fromDEG(210) );
    wind.setSpeed( Units::Speed::fromKN(10) );
    GlobalObject::navigator()->setWind(wind);

    // Set up route
    GlobalObject::navigator()->flightRoute()->clear();

    // Settings
    GlobalObject::globalSettings()->setAirspaceAltitudeLimit({});
    GlobalObject::globalSettings()->setHideGlidingSectors(true);
    emit requestFollowGPS(true);
    delay(1s);

    //
    // GENERATE SCREENSHOTS FOR GOOGLE PLAY
    //
    // The ten-inch renders double as Flathub screenshots:
    // packaging/flatpak/publish_screenshots.py wraps them in a window frame,
    // and the captions in enrouteText's desktop/linux/*.appdata.xml.in follow
    // the scene order below. Keep both in step when scenes are added, removed
    // or reordered.
    //

    {
        foreach(auto device, devices)
        {
            emit requestMapBearingPolicy(1);
            emit requestShowSideView(false);

            auto language = QLocale::system().name().replace(u"_"_s, u"-"_s);
            qWarning() << "lang" << language;
            {
                if (device == u"phone"_s)
                {
                    applicationWindow->setProperty("width", 1080/2.5);
                    applicationWindow->setProperty("height", 1920/2.5);
                }
                if (device == u"sevenInch"_s)
                {
                    applicationWindow->setProperty("width", 1920/2);
                    applicationWindow->setProperty("height", 1200/2);
                }
                if (device == u"tenInch"_s)
                {
                    applicationWindow->setProperty("width", 1920/2);
                    applicationWindow->setProperty("height", 1200/2);
                }
                if (device == u"macos"_s)
                {
                    applicationWindow->setProperty("width", 1440);
                    applicationWindow->setProperty("height", 900);
                }


                qWarning() << "Generating screenshots for Google Play" << device;
                int count = 1;

                // Generate directory
                const QDir dir;
                dir.mkpath(QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots").arg(language, device));

                // Enroute near EDSB
                {
                    qWarning() << "… En route near EDSB";
                    trafficSimulator->setCoordinate( {48.8442094, 8.45, Units::Distance::fromFT(7512).toM()} );
                    trafficSimulator->setBarometricHeight( Units::Distance::fromFT(7480) );
                    trafficSimulator->setTT( Units::Angle::fromDEG(30) );
                    trafficSimulator->setGS( Units::Speed::fromKN(91) );
                    trafficSimulator->setVSpeed( Units::Speed::fromFPM(-300) );

                    GlobalObject::navigator()->flightRoute()->clear();
                    GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTL")) );
                    GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("KRH")) );
                    GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTY")) );

                    emit requestZoomLevel(11);
                    emit requestMapBearingPolicy(1);
                    delay(8s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    GlobalObject::navigator()->flightRoute()->clear();
                }

                // Approaching EDDS with side view
                {
                    qWarning() << "… Approaching EDDS";
                    trafficSimulator->setCoordinate( {48.45, 9.1744, Units::Distance::fromFT(4000).toM()} );
                    trafficSimulator->setBarometricHeight( Units::Distance::fromFT(4000) );
                    trafficSimulator->setTT( Units::Angle::fromDEG(30) );
                    trafficSimulator->setGS( Units::Speed::fromKN(120) );
                    trafficSimulator->setVSpeed( Units::Speed::fromFPM(-300) );
                    emit requestZoomLevel(10);
                    emit requestMapBearingPolicy(1);
                    emit requestShowSideView(true);
                    delay(10s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    emit requestShowSideView(false);
                }

                // Approaching EDDR
                {
                    qWarning() << "… Approaching EDDR";
                    trafficSimulator->setCoordinate( {49.30, 7.0028, Units::Distance::fromFT(5500).toM()} );
                    trafficSimulator->setBarometricHeight( Units::Distance::fromFT(5500) );
                    trafficSimulator->setTT( Units::Angle::fromDEG(158) );
                    trafficSimulator->setGS( Units::Speed::fromKN(91) );
                    emit requestZoomLevel(12);
                    emit requestMapBearingPolicy(1);
                    delay(10s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                }

                // Approaching EDTF w/ traffic
                {
                    qWarning() << "… EDTF Traffic";
                    const QGeoCoordinate ownPosition(48.00144, 7.76231, 604);
                    trafficSimulator->setCoordinate( ownPosition );
                    trafficSimulator->setBarometricHeight( Units::Distance::fromM(600) );
                    trafficSimulator->setTT( Units::Angle::fromDEG(36) );
                    trafficSimulator->setGS( Units::Speed::fromKN(92) );
                    emit requestZoomLevel(13);
                    emit requestFollowGPS(true);
                    emit requestMapBearingPolicy(1);
                    const QGeoCoordinate trafficPosition(48.0103, 7.8052, 540);
                    QGeoPositionInfo trafficInfo;
                    trafficInfo.setCoordinate(trafficPosition);
                    trafficInfo.setAttribute(QGeoPositionInfo::Direction, 160);
                    trafficInfo.setAttribute(QGeoPositionInfo::GroundSpeed, Units::Speed::fromKN(70).toMPS() );
                    trafficInfo.setAttribute(QGeoPositionInfo::VerticalSpeed, -2);
                    trafficInfo.setTimestamp( QDateTime::currentDateTimeUtc() );
                    Traffic::TrafficFactorData_WithPosition trafficFactor1{
                        .data = {
                            .alarmLevel = 0,
                            .hDist = Units::Distance::fromM(1000),
                            .ID = QStringLiteral("newID"),
                            .type = Traffic::TrafficFactor_Abstract::Aircraft,
                            .vDist = Units::Distance::fromM(17),
                        },
                        .positionInfo = Positioning::PositionInfo(trafficInfo, u"DemoRunner"_s),
                    };
                    trafficSimulator->addTraffic(trafficFactor1);

                    delay(8s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    trafficSimulator->removeTraffic();
                    trafficSimulator->clearTrafficFactor_DistanceOnly();
                    delay(20s);
                }

                // Erfurt Airport Info
                {
                    qWarning() << "… EDDE Info Page";
                    auto waypoint = GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDDE"));
                    emit requestOpenWaypointDescription(waypoint);
                    delay(5s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    requestCloseWaypointDescription();
                }

                // Weather Dialog
                {

                    qWarning() << "… LFSB Weather Dialog";
                    auto *obs = new Weather::Observer(this);
                    obs->setWaypoint( GlobalObject::geoMapProvider()->findByID(u"LFSB"_s));
                    emit requestOpenWeatherDialog(obs);
                    delay(4s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    emit requestClosePages();
                }

                // Nearby waypoints
                {
                    qWarning() << "… Nearby Waypoints Page";
                    emit requestOpenNearbyPage();
                    delay(4s);
                    saveScreenshot(manual, applicationWindow, QStringLiteral("fastlane/metadata/android/%1/images/%2Screenshots/%3_%1.png").arg(language, device).arg(count++));
                    emit requestClosePages();
                }

            }
        }
    }

    // Done. Terminate the program.
    qWarning() << "… done. Exiting…";
    QGuiApplication::exit();
#endif
}

void DemoRunner::generateManualScreenshots()
{
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
    Q_ASSERT(m_engine != nullptr);

    emit requestClosePages();

    // Obtain pointers to QML items
    auto* applicationWindow = qobject_cast<QQuickWindow*>(findQQuickItem(QStringLiteral("applicationWindow"), m_engine));
    Q_ASSERT(applicationWindow != nullptr);

    // For consistency, remove all non-canonical data sources
    GlobalObject::trafficDataProvider()->removeDataSources();

    // Check that all data required for the screenshots is available
    const QStringList requiredWaypointIDs = {u"EDFE"_s, u"EDFW"_s, u"EDQD"_s, u"EDSB"_s,
                                             u"EDTF"_s, u"EDTL"_s, u"EDTY"_s, u"KRH"_s};
    const QString requiredVAC = u"LFGA-OPER"_s;
    const QString missingItems = missingScreenshotRequirements(m_engine, requiredWaypointIDs, requiredVAC);
    if (!missingItems.isEmpty())
    {
        qCritical().noquote() << u"Cannot generate manual screenshots. %1 Please make sure that up-to-date aviation maps for Germany and the VAC collection for France are installed."_s.arg(missingItems);
        QGuiApplication::exit(-1);
        return;
    }

    // Set up traffic simulator
    GlobalObject::globalSettings()->setPositioningByTrafficDataReceiver(true);
    auto* trafficSimulator = new Traffic::TrafficDataSource_Simulate(false, GlobalObject::trafficDataProvider());
    GlobalObject::trafficDataProvider()->addDataSource( trafficSimulator );
    trafficSimulator->connectToTrafficReceiver();
    delay(5s);

    // Set up aircraft
    Navigation::Aircraft acft;
    acft.setName(QStringLiteral("D-EULL"));
    acft.setHorizontalDistanceUnit(Navigation::Aircraft::NauticalMile);
    acft.setVerticalDistanceUnit(Navigation::Aircraft::Feet);
    acft.setFuelConsumptionUnit(Navigation::Aircraft::LiterPerHour);
    acft.setCruiseSpeed(Units::Speed::fromKN(90));
    acft.setDescentSpeed(Units::Speed::fromKN(120));
    acft.setMinimumSpeed(Units::Speed::fromKN(65));
    acft.setFuelConsumption(Units::VolumeFlow::fromLPH(18));
    (void)Librarian::saveAircraft(acft.name(), acft);
    (void)GlobalObject::navigator()->selectAircraft(acft.name());

    // Set up wind
    Weather::Wind wind;
    wind.setDirectionFrom( Units::Angle::fromDEG(210) );
    wind.setSpeed( Units::Speed::fromKN(10) );
    GlobalObject::navigator()->setWind(wind);

    // Set up route
    GlobalObject::navigator()->flightRoute()->clear();

    // Settings
    GlobalObject::globalSettings()->setAirspaceAltitudeLimit({});
    GlobalObject::globalSettings()->setHideGlidingSectors(true);
    emit requestFollowGPS(true);
    delay(1s);


    //
    // GENERATE SCREENSHOTS FOR MANUAL
    //
    qWarning() << "Generating screenshots for manual";

    // Resize window
    applicationWindow->setProperty("width", 400);
    applicationWindow->setProperty("height", 600);

    // Clear flight route
    GlobalObject::navigator()->flightRoute()->clear();

    // Approaching EDDS with side view
    {
        qWarning() << "… Approaching EDDS";
        trafficSimulator->setCoordinate( {48.45, 9.1744, Units::Distance::fromFT(4000).toM()} );
        trafficSimulator->setBarometricHeight( Units::Distance::fromFT(4000) );
        trafficSimulator->setTT( Units::Angle::fromDEG(30) );
        trafficSimulator->setGS( Units::Speed::fromKN(120) );
        trafficSimulator->setVSpeed( Units::Speed::fromFPM(-300) );
        emit requestZoomLevel(10);
        emit requestMapBearingPolicy(1);
        emit requestShowSideView(true);
        delay(5s);
        applicationWindow->grabWindow().save(QStringLiteral("05-01-01-SideView.png"));
        emit requestShowSideView(false);
    }

    // Route page
    {
        qWarning() << "… Route Page";
        GlobalObject::navigator()->flightRoute()->clear();
        emit requestOpenRoutePage();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("02-02-01-RouteEmpty.png"));

        // Set data for a reasonable route
        GlobalObject::navigator()->flightRoute()->clear();
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTF")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("KRH")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDFW")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDQD")) );

        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("02-02-02-RouteNonEmpty.png"));

        emit requestOpenFlightRouteAddWPDialog();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("02-02-03-AddWP.png"));
        emit requestClosePages();
        GlobalObject::navigator()->flightRoute()->clear();
    }

    // Route and Wind page, reference chapter
    {
        qWarning() << "… Route and Wind Page (reference)";
        GlobalObject::navigator()->flightRoute()->clear();
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTF")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("KRH")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDFW")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDQD")) );
        emit requestOpenRoutePage();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("05-09-01-Route.png"));

        emit requestShowWindTab();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("05-09-02-Wind.png"));

        emit requestClosePages();
        GlobalObject::navigator()->flightRoute()->clear();
    }

    // Enroute near EDSB
    {
        qWarning() << "… En route near EDSB";
        trafficSimulator->setCoordinate( {48.8442094, 8.45, Units::Distance::fromFT(7512).toM()} );
        trafficSimulator->setBarometricHeight( Units::Distance::fromFT(7480) );
        trafficSimulator->setTT( Units::Angle::fromDEG(30) );
        trafficSimulator->setGS( Units::Speed::fromKN(91) );

        GlobalObject::navigator()->flightRoute()->clear();
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTL")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("KRH")) );
        GlobalObject::navigator()->flightRoute()->append( GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDTY")) );

        emit requestZoomLevel(11);
        emit requestMapBearingPolicy(1); // TTUp
        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("02-02-04-EnRoute.png"));
        GlobalObject::navigator()->flightRoute()->clear();
    }

    // Aircraft page
    {
        qWarning() << "… Aircraft Page";
        emit requestOpenAircraftPage();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("01-03-04-Aircraft.png"));
        emit requestClosePages();
    }

    // Nearby waypoints
    {
        qWarning() << "… Nearby Waypoints Page";
        emit requestOpenNearbyPage();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("02-02-01-Nearby.png"));
        emit requestClosePages();
    }

    // Main menu
    {
        qWarning() << "… Main Menu";
        emit requestOpenDrawer(true);
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("05-01-02-MainMenu.png"));
        emit requestOpenDrawer(false);
        delay(1s);
    }

    // Pages that show a simple list or form. The library pages show the content
    // of the user's libraries. The script generateManualAssets.sh in the
    // repository enrouteManual therefore runs the app with demo libraries.
    {
        const QList<std::pair<QString, QString>> pages = {
            {u"SettingsPage.qml"_s, u"05-03-01-Settings.png"_s},
            {u"VAC.qml"_s, u"05-10-01-ApproachCharts.png"_s},
            {u"FlightRouteLibrary.qml"_s, u"05-14-01-RouteLibrary.png"_s},
            {u"DataManagerPage.qml"_s, u"05-15-01-MapsAndData.png"_s},
            {u"WaypointLibraryPage.qml"_s, u"05-16-01-WaypointLibrary.png"_s}};
        for (const auto& [page, fileName] : pages)
        {
            qWarning() << "…" << page;
            emit requestOpenPage(u"pages/%1"_s.arg(page));
            delay(3s);
            applicationWindow->grabWindow().save(fileName);
        }

        // The waypoint library is still open. Select two waypoints.
        qWarning() << "… Selection Mode";
        tapListRow(applicationWindow, u"Feldberg Summit"_s, 1500ms);
        tapListRow(applicationWindow, u"Hohenzollern Castle"_s, 50ms);
        delay(1s);
        applicationWindow->grabWindow().save(QStringLiteral("07-02-01-SelectionMode.png"));
        emit requestClosePages();
        delay(1s);
    }

    // Connection info
    {
        qWarning() << "… Connection Info";
        DemoSerialPort connection(this);
        emit requestOpenDialog(u"dialogs/ConnectionInfoDialog.qml"_s, {{u"connection"_s, QVariant::fromValue<QObject*>(&connection)}});
        delay(1s);
        for (const auto* sentence : {"$PFLAU,2,1,2,1,0,,0,,,*4E",
                                     "$GPGGA,101530,4801.33,N,00749.95,E,1,08,1.1,1000,M,48,M,,*7A",
                                     "$PGRMZ,3281,F,2*02",
                                     "$PFLAA,0,1850,-640,120,2,DD8451,215,,52,0.4,8*7F",
                                     "$PFLAA,0,-2400,910,-85,2,DDA3F2,40,,31,1.8,1*51"})
        {
            emit connection.dataReceived(QString::fromLatin1(sentence));
        }
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("06-01-01-ConnectionInfo.png"));
        emit requestClosePages();
        delay(1s);
    }

    // Waypoint editor
    {
        qWarning() << "… Waypoint Editor";
        GeoMaps::Waypoint const waypoint(QGeoCoordinate(48.3231, 8.9676, 855), u"Hohenzollern Castle"_s);
        emit requestOpenDialog(u"dialogs/WaypointEditor.qml"_s, {{u"waypoint"_s, QVariant::fromValue(waypoint)}});
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("06-04-01-WaypointEditor.png"));
        emit requestClosePages();
        delay(1s);
    }

    // NOTAM list. The data comes from the internet and might take a moment.
    {
        qWarning() << "… NOTAM List";
        const auto waypoint = GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDFE"));
        auto notamList = GlobalObject::notamProvider()->notams(waypoint);
        for (int attempt = 0; (attempt < 30) && (!notamList.isValid() || notamList.isEmpty()); ++attempt)
        {
            delay(1s);
            notamList = GlobalObject::notamProvider()->notams(waypoint);
        }
        if (notamList.isEmpty())
        {
            qWarning() << "No NOTAMs available for EDFE. Skipping the screenshot of the NOTAM list.";
        }
        else
        {
            emit requestOpenDialog(u"dialogs/NotamListDialog.qml"_s, {{u"notamList"_s, QVariant::fromValue(notamList)}, {u"waypoint"_s, QVariant::fromValue(waypoint)}});
            delay(2s);
            applicationWindow->grabWindow().save(QStringLiteral("06-05-01-NotamList.png"));
            emit requestClosePages();
            delay(1s);
        }
    }

    // Import dialog. The file does not say if it contains a flight route or a
    // waypoint library, so that the app has to ask.
    {
        qWarning() << "… Import Dialog";
        QTemporaryDir const dir;
        const QString fileName = dir.filePath(u"waypoints.geojson"_s);
        QFile file(fileName);
        if (file.open(QIODevice::WriteOnly))
        {
            file.write(R"({"type": "FeatureCollection", "features": [{"type": "Feature", "properties": {"name": "Feldberg Summit"}, "geometry": {"type": "Point", "coordinates": [8.0041, 47.8739]}}]})");
            file.close();
        }
        GlobalObject::fileExchange()->processFileOpenRequest(fileName);
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("06-06-01-Import.png"));
        QKeyEvent press(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(applicationWindow, &press);
        QKeyEvent release(QEvent::KeyRelease, Qt::Key_Escape, Qt::NoModifier);
        QCoreApplication::sendEvent(applicationWindow, &release);
        delay(1s);
    }

    // Weather
    {
        qWarning() << "… Weather Page";
        emit requestOpenWeatherPage();
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("02-03-01-Weather.png"));
    }

    // Weather Dialog
    {
        qWarning() << "… Weather Dialog";
        auto *obs = new Weather::Observer(this);
        obs->setWaypoint( GlobalObject::geoMapProvider()->findByID(u"EDSB"_s));
        emit requestOpenWeatherDialog(obs);
        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("02-03-02-WeatherDialog.png"));
        emit requestClosePages();
    }

    // EDTF Taxiway
    {
        qWarning() << "… EDTF Taxiway";
        trafficSimulator->setCoordinate( {48.02197, 7.83451, 240} );
        trafficSimulator->setBarometricHeight( Units::Distance::fromFT(800) );
        trafficSimulator->setTT( Units::Angle::fromDEG(160) );
        trafficSimulator->setGS( Units::Speed::fromKN(5) );
        emit requestZoomLevel(13);
        emit requestFollowGPS(true);
        emit requestMapBearingPolicy(0); // NUp
        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("01-03-01-ground.png"));
    }

    // Approaching EDDR
    {
        qWarning() << "… Approaching EDDR";
        trafficSimulator->setCoordinate( {49.35, 7.0028, Units::Distance::fromFT(5500).toM()} );
        trafficSimulator->setBarometricHeight( Units::Distance::fromFT(5500) );
        trafficSimulator->setTT( Units::Angle::fromDEG(170) );
        trafficSimulator->setGS( Units::Speed::fromKN(90) );
        emit requestZoomLevel(11);
        emit requestMapBearingPolicy(1); // TTUp
        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("01-03-02-flight.png"));
    }

    // Egelsbach Airport Info
    {
        qWarning() << "… EDFE Info Page";
        auto waypoint = GlobalObject::geoMapProvider()->findByID(QStringLiteral("EDFE"));
        Q_ASSERT(waypoint.isValid());
        requestOpenWaypointDescription(waypoint);
        emit requestMapBearingPolicy(0); // NUp
        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("01-03-03-EDFEinfo.png"));
        requestCloseWaypointDescription();
    }

    // Approaching EDTF w/ traffic
    {
        qWarning() << "… EDTF Traffic";
        const QGeoCoordinate ownPosition(48.00144, 7.76231, 604);
        trafficSimulator->setCoordinate( ownPosition );
        trafficSimulator->setBarometricHeight( Units::Distance::fromM(600) );
        trafficSimulator->setTT( Units::Angle::fromDEG(41) );
        trafficSimulator->setGS( Units::Speed::fromKN(92) );
        emit requestZoomLevel(13);
        emit requestFollowGPS(true);
        emit requestMapBearingPolicy(1); // TTUp
        const QGeoCoordinate trafficPosition(48.0103, 7.7952, 540);
        QGeoPositionInfo trafficInfo;
        trafficInfo.setCoordinate(trafficPosition);
        trafficInfo.setAttribute(QGeoPositionInfo::Direction, 160);
        trafficInfo.setAttribute(QGeoPositionInfo::GroundSpeed, Units::Speed::fromKN(70).toMPS() );
        trafficInfo.setAttribute(QGeoPositionInfo::VerticalSpeed, -2);
        trafficInfo.setTimestamp( QDateTime::currentDateTimeUtc() );
        Traffic::TrafficFactorData_WithPosition trafficFactor1{
            .data = {
                .alarmLevel = 0,
                .hDist = Units::Distance::fromM(1000),
                .ID = QStringLiteral("newID"),
                .type = Traffic::TrafficFactor_Abstract::Aircraft,
                .vDist = Units::Distance::fromM(17),
            },
            .positionInfo = Positioning::PositionInfo(trafficInfo, u"DemoRunner"_s),
        };
        trafficSimulator->addTraffic(trafficFactor1);

        Traffic::TrafficFactorData_DistanceOnly trafficFactor2{
            .data = {
                .alarmLevel = 1,
                .callSign = {},
                .hDist = Units::Distance::fromM(1000),
                .ID = QStringLiteral("newID"),
                .type = Traffic::TrafficFactor_Abstract::Aircraft,
            },
            .coordinate = ownPosition,
        };
        trafficSimulator->setTrafficFactor_DistanceOnly(trafficFactor2);

        delay(4s);
        applicationWindow->grabWindow().save(QStringLiteral("02-01-01-traffic.png"));
        trafficSimulator->removeTraffic();
        trafficSimulator->clearTrafficFactor_DistanceOnly();
        delay(40s);
    }

    // VAC with Colmar
    {
        qWarning() << "… approach chart for Colmar";
        trafficSimulator->setCoordinate( {48.1, 7.425, Units::Distance::fromFT(7512).toM()} );
        trafficSimulator->setBarometricHeight( Units::Distance::fromFT(7480) );
        trafficSimulator->setTT( Units::Angle::fromDEG(270) );
        trafficSimulator->setGS( Units::Speed::fromKN(89) );

        emit requestVAC(requiredVAC);
        delay(2s);
        emit requestMapBearingPolicy(0); // NUp
        delay(2s);
        applicationWindow->grabWindow().save(QStringLiteral("03-03-VAC.png"));
        emit requestVAC(u""_s);
    }

    // Done. Terminate the program.
    QGuiApplication::exit();
#endif
}

void DemoRunner::saveScreenshot(bool manual, QQuickWindow* window, const QString& path)
{
    if (manual)
    {
        qWarning() << "… Take screenshot now";
        delay(3s);
    }
    else
    {
        Platform::PlatformAdaptor_Abstract::saveScreenshot(window->grabWindow(), path);
    }

}


void DemoRunner::setEngine(QQmlApplicationEngine* engine)
{
    m_engine = engine;

    // Collect everything that the QML engine complains about. This includes
    // run-time errors in bindings and signal handlers, which is what a wrong
    // id or a missing required property produces. The smoke test reports
    // them; main() calls setEngine() before main.qml is loaded, so that
    // problems during start-up are seen as well.
    connect(m_engine, &QQmlApplicationEngine::warnings, this, [this](const QList<QQmlError>& warnings) {
        for (const auto& warning : warnings)
        {
            m_qmlProblems << warning.toString();
        }
    });
}


void DemoRunner::runSmokeTest()
{
    Q_ASSERT(m_engine != nullptr);

    // Seed some data, so that the lists on the pages have entries and their
    // delegates are instantiated. main() enables the QStandardPaths test mode
    // for the smoke test, so none of this reaches the user's files.
    auto* trafficSimulator = new Traffic::TrafficDataSource_Simulate(false, GlobalObject::trafficDataProvider());
    GlobalObject::trafficDataProvider()->addDataSource(trafficSimulator);
    trafficSimulator->connectToTrafficReceiver();
    const GeoMaps::Waypoint waypointA(QGeoCoordinate(48.0228, 7.8322), u"Smoke Test A"_s);
    const GeoMaps::Waypoint waypointB(QGeoCoordinate(48.3695, 7.8277), u"Smoke Test B"_s);
    GlobalObject::waypointLibrary()->add(waypointA);
    GlobalObject::navigator()->flightRoute()->clear();
    GlobalObject::navigator()->flightRoute()->append(waypointA);
    GlobalObject::navigator()->flightRoute()->append(waypointB);
    (void)GlobalObject::navigator()->flightRoute()->save(Librarian::fullPath(Librarian::Routes, u"Smoke Test"_s));
    (void)Librarian::saveAircraft(u"Smoke Test"_s, GlobalObject::navigator()->aircraft());
    (void)GlobalObject::navigator()->selectAircraft(u"Smoke Test"_s);
    auto* weatherStation = new Weather::Observer(this);
    weatherStation->setWaypoint(waypointA);
    const auto flightLogEnabled = GlobalObject::globalSettings()->flightLogEnabled();
    if (flightLogEnabled)
    {
        // The flights have fixed identities, so that repeated smoke tests do
        // not fill the log: FlightLog::save() replaces a flight whose
        // identity is in the log already.
        Flightlog::Flight flightA(QUuid(u"{5fd1a6c2-7b0e-4a53-9a44-000000000001}"_s));
        flightA.setDepartureICAO(u"EDTF"_s);
        flightA.setArrivalICAO(u"EDFE"_s);
        flightA.setStartTime(QDateTime(QDate(2026, 1, 10), QTime(10, 0), QTimeZone::UTC));
        flightA.setLandingTime(QDateTime(QDate(2026, 1, 10), QTime(11, 15), QTimeZone::UTC));
        flightA.setAircraftCallsign(u"D-EABC"_s);
        flightA.setPilotName(u"Smoke Test"_s);
        Flightlog::Flight flightB(QUuid(u"{5fd1a6c2-7b0e-4a53-9a44-000000000002}"_s));
        flightB.setDepartureICAO(u"EDFE"_s);
        flightB.setStartTime(QDateTime(QDate(2026, 1, 11), QTime(9, 30), QTimeZone::UTC));
        GlobalObject::flightLog()->save(flightA);
        GlobalObject::flightLog()->save(flightB);
    }
    delay(2s);

    // Pages. MapPage is the initial page and always present; the flight log
    // page is visited only in builds where the user can reach it, that is, in
    // builds with the CMake option FLIGHTLOG. Manual.qml
    // shows the manual in a WebView and is reachable only on Android and iOS
    // (see Global.openManual and the manual menu in main.qml); on the desktop
    // platforms the manual opens in the external browser. Qt WebView aborts
    // the process (qFatal) when no backend plug-in is available, which is the
    // case on Linux unless Qt WebEngine is installed, so the page is visited
    // only where the app actually uses it.
    QStringList pages = {u"AircraftLibrary.qml"_s,
                         u"BugReportPage.qml"_s,
                         u"ConnectionManager.qml"_s,
                         u"DataManagerPage.qml"_s,
                         u"DonatePage.qml"_s,
                         u"FlightRouteEditor.qml"_s,
                         u"FlightRouteLibrary.qml"_s,
                         u"InfoPage.qml"_s,
#if defined(Q_OS_ANDROID) || defined(Q_OS_IOS)
                         u"Manual.qml"_s,
#endif
                         u"Nearby.qml"_s,
                         u"ParticipatePage.qml"_s,
                         u"Positioning.qml"_s,
                         u"PressureAltitude.qml"_s,
                         u"PrivacyPage.qml"_s,
                         u"SettingsPage.qml"_s,
                         u"TrafficReceiver.qml"_s,
                         u"VAC.qml"_s,
                         u"WaypointLibraryPage.qml"_s,
                         u"Weather.qml"_s};
    if (flightLogEnabled)
    {
        pages.append(u"FlightLogPage.qml"_s);
    }
    for (const auto& page : std::as_const(pages))
    {
        qInfo().noquote() << u"Smoke test: opening page %1"_s.arg(page);
        emit requestOpenPage(u"pages/%1"_s.arg(page));
        delay(1s);
    }
    // The aircraft editor requires a library entry, which main.qml supplies
    qInfo().noquote() << u"Smoke test: opening page AircraftEditor.qml"_s;
    emit requestOpenAircraftPage();
    delay(1s);
    emit requestClosePages();
    delay(500ms);

    // Dialogs, with the properties they require. FirstRunDialog is skipped
    // because it requests system permissions; the flight log entry editor is
    // skipped while the flight log is under development.
    const QList<std::pair<QString, QVariantMap>> dialogs = {
        {u"AddBTDeviceDialog.qml"_s, {}},
        {u"AircraftSelectionDialog.qml"_s, {}},
        {u"ConnectionInfoDialog.qml"_s, {{u"connection"_s, QVariant::fromValue<QObject*>(trafficSimulator)}}},
        {u"ErrorDialog.qml"_s, {}},
        {u"FlightRouteSaveDialog.qml"_s, {}},
        {u"FlightRecordingDialog.qml"_s, {}},
        {u"LongTextDialog.qml"_s, {{u"title"_s, u"Smoke test"_s}, {u"text"_s, u"<p>Smoke test</p>"_s}}},
        {u"MetarTafDialog.qml"_s, {{u"weatherStation"_s, QVariant::fromValue(weatherStation)}}},
        {u"NotamListDialog.qml"_s, {{u"notamList"_s, QVariant::fromValue(NOTAM::NOTAMList())}, {u"waypoint"_s, QVariant::fromValue(waypointA)}}},
        {u"PrivacyWarning.qml"_s, {{u"text"_s, u"Smoke test"_s}, {u"url"_s, u"https://akaflieg-freiburg.github.io/enroute/"_s}}},
        {u"RenameVACDialog.qml"_s, {{u"oldName"_s, u"Smoke test"_s}}},
        {u"WaypointDescription.qml"_s, {{u"waypoint"_s, QVariant::fromValue(waypointA)}}},
        {u"WaypointEditor.qml"_s, {{u"waypoint"_s, QVariant::fromValue(waypointA)}}},
    };
    for (const auto& [dialog, properties] : dialogs)
    {
        qInfo().noquote() << u"Smoke test: opening dialog %1"_s.arg(dialog);
        emit requestOpenDialog(u"dialogs/%1"_s.arg(dialog), properties);
        delay(1s);
        emit requestClosePages();
        delay(300ms);
    }

    // The weather dialog has its own request path, used by the screenshot
    // generator; exercise it as well.
    qInfo().noquote() << u"Smoke test: opening the weather dialog"_s;
    emit requestOpenWeatherDialog(weatherStation);
    delay(1s);
    emit requestClosePages();
    delay(300ms);

    // Main menu
    qInfo().noquote() << u"Smoke test: opening the main menu"_s;
    emit requestOpenDrawer(true);
    delay(500ms);
    emit requestOpenDrawer(false);
    delay(500ms);

    const auto problems = m_qmlProblems;
    if (problems.isEmpty())
    {
        qInfo().noquote() << u"Smoke test passed: %1 pages and %2 dialogs opened without QML warnings."_s.arg(pages.size()).arg(dialogs.size());
        QGuiApplication::exit(0);
        return;
    }
    qCritical().noquote() << u"Smoke test failed. The QML engine reported %1 problem(s):"_s.arg(problems.size());
    for (const auto& problem : problems)
    {
        qCritical().noquote() << u"  %1"_s.arg(problem);
    }
    QGuiApplication::exit(1);
}
