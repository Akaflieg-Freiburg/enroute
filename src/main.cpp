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

#include <QCommandLineParser>
#include <QDebug>
#include <QFile>
#include <QFontDatabase>
#include <QGeoCoordinate>
#include <QGuiApplication>
#include <QIcon>
#include <QMetaType>
#include <QQmlApplicationEngine>
#include <QStandardPaths>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QSettings>
#include <QTranslator>
#include <cstdlib>

#if __has_include (<QtWebView/QtWebView>)
#include <QtWebView/QtWebView>
#endif
#if __has_include (<QApplication>)
#include <QApplication>
#endif

#if !defined(Q_OS_ANDROID) and !defined(Q_OS_IOS)
#include <kdsingleapplication.h>
#endif

#if defined(Q_OS_IOS)
#include "ios/ObjCAdapter.h"
#endif

#include "DemoRunner.h"
#include "GlobalObject.h"
#include "Librarian.h"
#include "config.h"
#include "geomaps/Airspace.h"
#include "platform/FileExchange.h"
#include "platform/PlatformAdaptor.h"
#include "traffic/Warning.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;

auto main(int argc, char *argv[]) -> int
{
    // It seems that MapBoxGL does not work well with threaded rendering, so we disallow that.
    qputenv("QSG_RENDER_LOOP", "basic");
    // Might help with ANRs under Android
    qputenv("QT_ANDROID_DISABLE_ACCESSIBILITY", "1");

#if defined(Q_OS_LINUX)
    // Silence warnings on Linux: "Failed to register with host portal", "Could not register
    // app ID: Connection already associated with an application ID", and the harmless Qt
    // Wayland bug "QWaylandTextInputv3::disableSurface ... Trying to disable ... but 0x0 is
    // focused" that appears whenever a text field loses focus under a text-input-v3 compositor.
    QLoggingCategory::setFilterRules(u"qt.qpa.services.warning=false\n"
                                      "qt.qpa.wayland.textinput.warning=false"_s);
#endif

    // Register types
    qRegisterMetaType<GeoMaps::Airspace>();
    qRegisterMetaType<Platform::FileExchange_Abstract::FileFunction>();
    qRegisterMetaType<Traffic::Warning>();
    qRegisterMetaType<QGeoCoordinate>("QGeoCoordinate");

    // Required by the maplibre plugin to QtLocation
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

// Set up application
#if __has_include (<QtWebView/QtWebView>)
    QtWebView::initialize();
#endif
#if defined(Q_OS_ANDROID) or defined(Q_OS_IOS)
    QGuiApplication app(argc, argv);
#else
    QApplication app(argc, argv);
    QGuiApplication::setDesktopFileName(QStringLiteral("de.akaflieg_freiburg.enroute"));
#endif

    // The smoke test (see DemoRunner::runSmokeTest) must not touch the user's
    // data. Enable the QStandardPaths test mode before anything computes a
    // data path.
    if (app.arguments().contains(u"--smoke-test"_s))
    {
        QStandardPaths::setTestModeEnabled(true);
    }
    QCoreApplication::setOrganizationName(QStringLiteral("Akaflieg Freiburg"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("akaflieg_freiburg.de"));
    QCoreApplication::setApplicationName(QStringLiteral("enroute flight navigation"));
    QCoreApplication::setApplicationVersion(QStringLiteral(ENROUTE_VERSION_STRING));
#if !defined(Q_OS_MACOS)
    // On macOS, this would replace the bundle icon in the Dock with an image
    // that lacks the margins of Apple's icon grid
    QGuiApplication::setWindowIcon(QIcon(u":/icons/appIcon.png"_s));
#endif

    // Install the B612 fonts, see Global.instrumentFontFamily
    for (const auto& fontFile : {u":/fonts/B612-Regular.ttf"_s, u":/fonts/B612-Bold.ttf"_s})
    {
        if (QFontDatabase::addApplicationFont(fontFile) < 0)
        {
            qWarning() << "Unable to load font" << fontFile;
        }
    }

    // Install translators
    auto preferredLanguage = GlobalObject::platformAdaptor()->language();
    auto* enrouteTranslator = new QTranslator(&app);
    if (enrouteTranslator->load(QStringLiteral(":i18n/enroute_%1.qm").arg(preferredLanguage)))
    {
        QCoreApplication::installTranslator(enrouteTranslator);
    }
    else
    {
        delete enrouteTranslator;
    }
    enrouteTranslator = new QTranslator(&app);
    if (enrouteTranslator->load(QStringLiteral(":i18n/qtbase_%1.qm").arg(QLocale::system().name().left(2))))
    {
        QCoreApplication::installTranslator(enrouteTranslator);
    }
    else
    {
        delete enrouteTranslator;
    }
    enrouteTranslator = new QTranslator(&app);
    if (enrouteTranslator->load(QStringLiteral(":i18n/qtdeclarative_%1.qm").arg(QLocale::system().name().left(2))))
    {
        QCoreApplication::installTranslator(enrouteTranslator);
    }
    else
    {
        delete enrouteTranslator;
    }


    // Workaround for crappy Hauwei and Samsung devices.
    //
    // On Huawei devices, set the environment variable "QT_ANDROID_NO_EXIT_CALL", which
    // prevents an exit() call, and thereby prevents a crash on these devices. Same problem on Samsung Galaxy S21 devices with Android 12.
    qputenv("QT_ANDROID_NO_EXIT_CALL", "1");


    // Command line parsing
    QCommandLineParser parser;
    parser.setApplicationDescription(QCoreApplication::translate("main", "Enroute Flight Navigation is a free navigation app for VFR pilots,\ndeveloped as a project of Akaflieg Freiburg."));
    parser.addHelpOption();
    parser.addVersionOption();
    QCommandLineOption const googlePlayScreenshotOption(
        QStringLiteral("sg"),
        QCoreApplication::translate("main",
                                    "Run simulator and generate screenshots for Google Play"));
    parser.addOption(googlePlayScreenshotOption);
    QCommandLineOption const macosScreenshotOption(
        QStringLiteral("smac"),
        QCoreApplication::translate("main", "Run simulator and generate screenshots for macOS")
    );
    parser.addOption(macosScreenshotOption);
    QCommandLineOption const iosScreenshotOption(
        QStringLiteral("si"),
        QCoreApplication::translate("main", "Run simulator and generate screenshots for iOS"));
    parser.addOption(iosScreenshotOption);
    QCommandLineOption const manualScreenshotOption(
        QStringLiteral("sm"),
        QCoreApplication::translate("main",
                                    "Run simulator and generate screenshots for the manual"));
    parser.addOption(manualScreenshotOption);
    QCommandLineOption const smokeTestOption(
        u"smoke-test"_s,
        QCoreApplication::translate("main",
                                    "Open every page and dialog once, then quit. The exit code is 1 if the QML engine reported problems. Runs with QStandardPaths test mode, so user data is untouched."));
    parser.addOption(smokeTestOption);
    QCommandLineOption const extractStringOption(
        u"string"_s,
        QCoreApplication::translate(
            "main", "look up string using Librarian::getStringFromRessource and print it to stdout"),
        QCoreApplication::translate("main", "string name"));
    parser.addOption(extractStringOption);
    parser.addPositionalArgument(QStringLiteral("[fileName]"), QCoreApplication::translate("main", "File to import."));
    parser.process(app);

    auto positionalArguments = parser.positionalArguments();
    if (positionalArguments.length() > 1)
    {
        parser.showHelp(-1);
    }
    QString const stringName = parser.value(extractStringOption);
    if (!stringName.isEmpty())
    {
        QTextStream out(stdout);
        out << Librarian::getStringFromRessource(stringName);
        return 0;
    }

#if !defined(Q_OS_ANDROID) and !defined(Q_OS_IOS)
    // Single application on desktops
    KDSingleApplication kdsingleapp;
    if (!kdsingleapp.isPrimaryInstance())
    {
        if (!positionalArguments.empty())
        {
            kdsingleapp.sendMessage(positionalArguments[0].toUtf8());
        }
        else
        {
            kdsingleapp.sendMessage(QByteArray());
        }
        return 0;
    }
#endif

    // Create mobile platform adaptor and ask to disable to screen saver.
    GlobalObject::platformAdaptor()->disableScreenSaver();
    if (positionalArguments.length() == 1)
    {
        GlobalObject::fileExchange()->processFileOpenRequest(positionalArguments[0], {});
    }

#if !defined(Q_OS_ANDROID) and !defined(Q_OS_IOS)
    QObject::connect(&kdsingleapp,
                     &KDSingleApplication::messageReceived,
                     GlobalObject::fileExchange(),
                     qOverload<const QByteArray&>(&Platform::FileExchange_Abstract::processFileOpenRequest));
#endif

    /*
     * Set up ApplicationEngine for QML
     */
    QQuickStyle::setStyle(u"Material"_s);

    // Work around a bug in Qt 6.12.1. Before the QML engine uses the compiled
    // code of a QML file, it checks that every C++ type the code refers to
    // still looks as it did at compile time, and it finds the type by the name
    // "<type>*" in the meta type system (qqml.cpp,
    // AOTLookupValidation::Validator::metaObjectForType). For QGeoCoordinate,
    // nobody registers that name. The check fails, and every QML file that
    // reads a property of a coordinate (the moving map, among others) silently
    // runs in the interpreter instead. Register the name here, before any QML
    // is loaded. To see whether Qt rejects compiled code, run the app with the
    // environment variable QV4_FAIL_ON_INVALID_AOT=1.
    (void)QMetaType::fromType<QGeoCoordinate*>().id();

    auto* engine = new QQmlApplicationEngine();
    engine->addImportPath(u":/"_s);

    engine->rootContext()->setContextProperty(QStringLiteral("global"), new GlobalObject(engine) );
    if (parser.isSet(smokeTestOption))
    {
        // Must happen before the load, so that start-up problems are recorded
        GlobalObject::demoRunner()->setEngine(engine);
    }
    engine->load(u"qrc:/qml/main.qml"_s);
#if defined(Q_OS_ANDROID)
    QNativeInterface::QAndroidApplication::hideSplashScreen(1);

    // Guard against rendering after the Android Surface is destroyed.
    //
    // android.app.background_running = true keeps the Qt event loop running
    // after the app is backgrounded, which is required for flight recording.
    // However, signals fired in the background can trigger QML repaints. With
    // the "basic" render loop (QSG_RENDER_LOOP=basic), Qt's platform plugin
    // already suspends rendering on onPause() before the Surface is destroyed,
    // so there is no race condition. We additionally hide the QQuickWindow on
    // Qt::ApplicationSuspended to prevent any queued repaints from executing
    // against the destroyed Surface.
    {
        auto* window = qobject_cast<QQuickWindow*>(engine->rootObjects().value(0));
        if (window != nullptr) {
            QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged,
                             window, [window](Qt::ApplicationState state) {
                                 window->setVisible(state != Qt::ApplicationSuspended);
                             });
        }
    }
#endif

    if (parser.isSet(googlePlayScreenshotOption))
    {
        GlobalObject::demoRunner()->setEngine(engine);
        QTimer::singleShot(1s, GlobalObject::demoRunner(), &DemoRunner::generateGooglePlayScreenshots);
    }
    if (parser.isSet(iosScreenshotOption))
    {
        GlobalObject::demoRunner()->setEngine(engine);
        QTimer::singleShot(3s, GlobalObject::demoRunner(), &DemoRunner::generateIosScreenshots);
    }
    if (parser.isSet(macosScreenshotOption))
    {
        GlobalObject::demoRunner()->setEngine(engine);
        QTimer::singleShot(3s, GlobalObject::demoRunner(), &DemoRunner::generateMacosScreenshots);
    }
    if (parser.isSet(manualScreenshotOption))
    {
        GlobalObject::demoRunner()->setEngine(engine);
        QTimer::singleShot(1s, GlobalObject::demoRunner(), &DemoRunner::generateManualScreenshots);
    }
    if (parser.isSet(smokeTestOption))
    {
        QTimer::singleShot(2s, GlobalObject::demoRunner(), &DemoRunner::runSmokeTest);
    }

    // Load GUI and enter event loop
    auto result = QGuiApplication::exec();

#if defined(Q_OS_IOS)
    // iOS terminates the app here, without time for an orderly teardown. Do not
    // use exit(): its static destructors close all SQLite connections while
    // MapLibre's cache thread may still be writing to one, which crashes.
    std::_Exit(result);
#endif

    // Ensure that the engine does not hold objects that will interfere when we close down.
    delete engine;
    GlobalObject::clear();

    // Terminate without running the destructor of QGuiApplication.
    //
    // Qt resolves host names on a thread pool inside QHostInfoLookupManager,
    // and blocks in QThreadPool::waitForDone() when QCoreApplication is
    // destroyed. A running getaddrinfo() cannot be interrupted, so with a dead
    // network the app would linger for the full resolver timeout after the
    // window is gone. See https://github.com/Akaflieg-Freiburg/enroute/issues/544
    //
    // At this point all state has been written to disk: the aboutToQuit
    // handlers have run inside exec(), and GlobalObject::clear() has destructed
    // GlobalSettings along with its QSettings member. The lock file and local
    // socket of KDSingleApplication are left behind, which is harmless; the
    // next start detects and removes them, exactly as it does after a crash.
    std::_Exit(result);
}


#ifdef Q_OS_ANDROID
// This is an ugly patch to disable all Android accessibility features. These
// features are known to be buggy, and lead to sporadic, hard-to-reproduce ANRs
// and odd behavior of the GUI.
//
// In principle, accessibility is disabled by the line
//
// > qputenv("QT_ANDROID_DISABLE_ACCESSIBILITY", "1");
//
// above, but it seems that this line is INOP on Qt 6.10.1. See
//
// > https://stackoverflow.com/questions/79857022/how-to-disable-accessibility-features-in-a-qt-app
//
// for details
extern "C" {
JNIEXPORT bool JNICALL
Java_org_qtproject_qt_android_QtNativeAccessibility_accessibilitySupported(JNIEnv *, jobject)
{
    qDebug() << "DISABLE ANDROID ACCESSIBILITY FEATURES";
    return false;
}
}
#endif
