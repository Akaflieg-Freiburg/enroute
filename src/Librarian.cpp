/***************************************************************************
 *   Copyright (C) 2020-2026 by Stefan Kebekus                             *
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
#include <QNetworkAccessManager>
#include <QStandardPaths>
#include <QSysInfo>
#include <QtGlobal>
#include <algorithm>

#include "config.h"
#include "Librarian.h"
#include "navigation/FlightRoute.h"

using namespace Qt::Literals::StringLiterals;


Librarian::Librarian(QObject *parent) : QObject(parent)
{

    // This app used to store flight routes in QStandardPaths::GenericDataLocation. However, Android 11
    // no longer allows this "Scoped Storage". We will therefore move our files from
    // QStandardPaths::GenericDataLocation to QStandardPaths::AppDataLocation, which is still writable
    // since we set "requestlegacystorage" in the manifest file and target Android 10. See
    // https://developer.android.com/training/data-storage/use-cases#opt-out-in-production-app
    auto oldlibraryPath = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/enroute flight navigation/flight routes"_s;
    auto libraryPath = directory(Routes);
    QDir const dir(oldlibraryPath);
    foreach(auto elt, dir.entryList( QStringList(), QDir::Files))
    {
        if (QFile::copy(oldlibraryPath + u"/"_s + elt, libraryPath + u"/"_s + elt))
        {
            QFile::remove(oldlibraryPath + u"/"_s + elt);
        }
    }
    dir.rmdir(oldlibraryPath);

    // The models watch the library directories. Create them after the
    // migration above, so that migrated routes are part of the first scan.
    m_aircraftModel = new FileLibraryModel(directory(Aircraft), u".json"_s, this);
    m_routesModel = new FileLibraryModel(directory(Routes), u".geojson"_s, this);
}


FileLibraryModel* Librarian::model(Librarian::Library library) const
{
    switch (library)
    {
    case Aircraft:
        return m_aircraftModel;
    case Routes:
        return m_routesModel;
    }
    return nullptr;
}


auto Librarian::getStringFromRessource(const QString &name) -> QString
{
    if (name == u"appUpdateRequired"_s)
    {
        return tr("<p>This version of <strong>Enroute Flight Navigation</strong> is outdated and will no longer receive map updates. "
                  "<strong>Please update this app at your earliest convenience.</strong></p>");
    }

    if (name == u":text/authors.html"_s)
    {
        return u"<p>"_s + tr("The app <strong>Enroute Flight Navigation</strong> was written by Stefan Kebekus, flight enthusiast since 1986 and member of the Akaflieg Freiburg flight club. Stefan flies gliders and motor planes.") + u"</p>"_s
               + u"<p><strong>"_s + tr("Address") + u"</strong>: Stefan Kebekus, Wintererstraße 77, 79104 Freiburg, Germany · <a href='mailto:stefan.kebekus@gmail.com'>stefan.kebekus@gmail.com</a></p>"_s
               + u"<h3>"_s + tr("Contributions") + u"</h3>"_s
               + u"<ul style='margin-left:-25px;'>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("iOS Version") + u":</strong> "_s + tr("The app has been ported to iOS by Simon Schneider, who also maintains the iOS port. Simon received his PPL license in 2024. Like Stefan, he is a member of the Akaflieg Freiburg flight club.")
               + u"</li>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("Programming") + u":</strong> "_s + tr("Heinz Blöchinger has helped us with file import functionality. After 15 years of alpine gliding, Heinz has fulfilled a big dream and now flies helicopters.")
               + u"</li>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("Programming") + u":</strong> "_s + tr("Christian Engelhardt implemented the OGN network connection, flight plan export and started the implementation of height density calculation. Christian is a PPL pilot in southern Germany, studied electrical engineering and works as an embedded software engineer.")
               + u"</li>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("Programming") + u":</strong> "_s + tr("Tom Linz completed height density calculation. He received his PPL license in late 2024. Tom works as a development engineer for safety systems.")
               + u"</li>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("Programming") + u":</strong> "_s + tr("Markus Marks helped to implement the side view. Based in southern Germany, Markus is an enthusiastic glider pilot software developer working in embedded systems.")
               + u"</li>"_s
               + u"<li>"_s
               + u"<strong>"_s + tr("Programming") + u":</strong> "_s + tr("Simon Schneider implemented the first working version of the side view.")
               + u"</li>"_s
               + u"</ul>"_s
               + tr(R"html(
<h3>Translations</h3>
)html") + u"<ul style='margin-left:-25px;'>"_s + tr(R"html(
<li><strong>French:</strong> Adrien Crovato and Luca Riva. Both are private pilots and aerospace engineers. Luca is also doing aerobatics.</li>
)html") + tr(R"html(
<li><strong>German:</strong> Markus Sachs. Markus flies trikes and is an enthusiastic 'Co' on everything else that flies.</li>
)html") + tr(R"html(
<li><strong>Italian:</strong> Ivan Battistella and Antonio Fardella. Antonio is an ultralight pilot with a passion for everything challenging.</li>
)html") + tr(R"html(
<li><strong>Polish:</strong> Sławek Mikuła.</li>
)html") + tr(R"html(
<li><strong>Spanish:</strong> Luca Riva.</li>
)html") + u"</ul>"_s + tr(R"html(
<h3>Alumni</h3>
)html") + u"<ul style='margin-left:-25px;'>"_s + tr(R"html(
<li>Luca Bertoncello (Italian translation)</li>
)html") + tr(R"html(
<li>Adrien Crovato (Integration of weather information)</li>
)html")
               + u"<li>Michael Horbaschk ("_s + tr("Manual") + u")</li>"_s
               + tr(R"html(
<li>Szymon Kocur (Polish translation)</li>
)html") + tr(R"html(
<li>Heiner Tholen (User interface)</li>
)html") + tr(R"html(
<li>Johannes Zellner (Geoid correction for altitude)</li>
)html") + u"</ul><p></p>"_s;
    }

    if (name == u":text/aviationMapMissing.html"_s)
    {
        return tr(R"html(
<p>We receive our aviation data from <a href="http://openaip.net">openAIP</a>. This is a not-for-profit organization where volunteers compile aviation data for many countries. If openAIP covers your country, we might be able to generate maps for it. First, however, we need to be reasonably sure that the openAIP data is accurate and complete. Please have a look at the <a href="http://maps.openaip.net">openAIP maps</a> and compare the display with an official aviation map of your country. Are the airfields there? Are runway lengths/orientations and frequencies correct? Are NavAids correctly displayed, with correct codes and frequencies? And what about airspaces?</p>

<p>If you are convinced that the data is good enough to be added, you can request to add the country. Please go to <a href="https://github.com/Akaflieg-Freiburg/enrouteServer/issues">this web site</a> and open an 'issue' with your request. Please tell us who you are, where you fly and how you convinced yourself that the data is good. If you find that the data is not good enough, you are welcome to join the openAIP project and help to improve the data.</p>

<p>Please understand that we program this free app in our spare time, as a service to the community. Sadly, I should point out that sending us impolite demands is not likely to give the result that you desire.</p>)html");
    }

    if (name == u":text/info_enroute.html"_s)
    {
        QString version(QStringLiteral(ENROUTE_VERSION_STRING));
        if (!QStringLiteral(GIT_COMMIT).isEmpty())
        {
            version += QStringLiteral(" • GIT #")+QStringLiteral(GIT_COMMIT);
        }
        return tr(R"html(<h3>Enroute Flight Navigation</h3>

<p>Version %1</p>

<p><strong>Enroute Flight Navigation</strong> is a free navigation app for VFR pilots, developed as a project of Akaflieg Freiburg.</p>

<ul style="margin-left:-25px;">
  <li>Simple, elegant and functional</li>
  <li>No ads, no commercial "pro" version</li>
  <li>No registration, no membership</li>
  <li>Does not spy on you</li>
  <li>100% Open Source, written without commercial interest</li>
</ul>

<p>Check <a href="https://akaflieg-freiburg.github.io/enroute/">the web site</a> for more information.</p>

<h3>Academic Sponsor</h3>
      
<p>The author gratefully acknowledges support by our academic sponsor, the <a href="https://www.uni-freiburg.de">University of Freiburg</a>.  The university kindly provides the infrastructure used to generate our maps, and the bandwidth required to serve them.</p>

<h3>Acknowledgments</h3>

<p>This program builds on a number of open source libraries, including <a href="https://github.com/nnaumenko/metaf">Metaf</a>, <a href="https://www.openssl.org">OpenSSL</a>, <a href="https://www.qt.io">Qt</a> and <a href="https://github.com/buelowp/sunset">sunset</a>.</p>

<p>Aeronautical data is kindly provided by the <a href="https://www.openaip.net">openAIP</a> and <a href="https://www.openflightmaps.org">open flightmaps</a> projects. Base maps are kindly provided by <a href="https://openmaptiles.org">OpenMapTiles</a>. Please refer to the documentation for more details.</p>)html").arg(version);
    }

    if (name == u":text/info_license.html"_s)
    {
        QString content;
        QFile file(QStringLiteral(":license_overview.html"));
        if (file.open(QIODevice::ReadOnly))
        {
            content = QString::fromUtf8(file.readAll());
        }
        return tr(R"html(
<h3>License</h3>

<p>
  The program <strong>Enroute Flight Navigation</strong>
  is licensed under the <a
  href="https://www.gnu.org/licenses/gpl-3.0-standalone.html">GNU
  General Public License V3</a> or, at your choice, any later
  version of this license.
</p>
)html")
                + tr(R"html(
<h4>Software and data included in the program</h4>

<p>
  Depending on platform and configuration, the following
  components might be included in the installation of
  <strong>Enroute Flight Navigation</strong>.
</p>

<ul style="margin-left:-25px;">
%1
</ul>
)html").arg(content);
    }

    if (name == u":text/privacy.html"_s)
    {
        return u"<p>"_s +
               tr("This Privacy Policy outlines the data handling practices for the app <strong>Enroute Flight Navigation</strong>.") + u" "_s +
               tr("We prioritize your privacy and do not collect or store personally identifiable information.") + u" "_s +
               tr("However, for the app to function properly, it must communicate with certain servers on the Internet.") + u" "_s +
               tr("The following sections list the servers that <strong>Enroute Flight Navigation</strong> communicates with and explain the communication purposes.") + u" "_s +
               u"</p>"_s +

               u"<p>"_s +
               tr("By using Enroute Flight Navigation, you agree to this Privacy Policy.") + u" "_s +
               tr("We may update this policy periodically, and any changes will be posted within the app.") +
               u"</p>"_s +

               u"<h3>"_s +
               tr("1. Data and Anonymization Server (enroute-data)") +
               u"</h3>"_s +

               u"<p>"_s +
               tr("<strong>Enroute Flight Navigation</strong> regularly communicates with the server <strong>enroute-data.akaflieg-freiburg.de</strong> (referred to as <strong>enroute-data</strong>), operated by Hetzner Online GmbH on behalf of Akaflieg Freiburg.") + u" "_s +
               tr("The server's primary role is to facilitate the app's functionality while maintaining user privacy.") + u" "_s +
               u"</p>"_s +

               u"<h4>"_s +
               tr("1.1. Data Collected") +
               u"</h4>"_s +

               u"<p>"_s +
               tr("In every communication with <strong>enroute-data</strong>, your device's IP address is transmitted to the server.") + u" "_s +
               tr("The server needs to know the IP address to respond.") +
               u"</p>"_s +

               u"<p>"_s +
               tr("The server stores the following data items in its log files.") +
               u"</p>"_s +

               u"<ul style='margin-left:-25px;'>"_s +
               u"<li>"_s + tr("<strong>Pseudonymized IP Address</strong>: The last byte of your IP address is replaced with a random number, ensuring it cannot identify you.") + u"</li>"_s +
               u"<li>"_s + tr("<strong>Access Data</strong>: Date and time of access, error codes, and data sent.") + u"</li>"_s +
               u"<li>"_s + tr("<strong>Software Information</strong>: The name of the web browser or software in use if the visitor’s software provides this information to the server.") + u" "_s +
               tr("<strong>Enroute Flight Navigation</strong> does not provide this information and sends a standard text ('Mozilla/5.0') instead.") + u"</li>"_s +
               u"<li>"_s + tr("<strong>Operating System:</strong> The operating system's name if the visitor’s software provides this information to the server.") + u" "_s +
               tr("<strong>Enroute Flight Navigation</strong> does not provide this information. ") + u"</li>"_s +
               u"</ul>"_s +

               u"<h4>"_s +
               tr("1.2. Communication: Data Download") +
               u"</h4>"_s +

               u"<p>"_s +
               tr("The app checks for updates and downloads data from <strong>enroute-data</strong> to provide current maps and aviation data.") + u" "_s +
               tr("Your IP address is transmitted in the process.") +
               u"</p>"_s +

               u"<h4>"_s +
               tr("1.3. Communication: NOTAM, METAR and TAF ") + u" "_s +
               u"</h4>"_s +

               u"<p>"_s +
               tr("<strong>Enroute Flight Navigation</strong> shows NOTAMs, METARs, and TAFs for airfields near your current location and your currently planned route.") + u" "_s +
               tr("It also shows NOTAMs, METARs, and TAFs for all waypoints you open in the app.") + u" "_s +
               tr("To provide this functionality, requests are transmitted to the server <strong>enroute-data</strong> at regular intervals and whenever new data is requested.") + u" "_s +
               tr("In addition to your device's IP address, the following data items will be sent.") + u" "_s +
               u"</p>"_s +

               u"<ul style='margin-left:-25px;'>"_s +
               u"<li>"_s + tr("Your current location") + u"</li>"_s +
               u"<li>"_s + tr("The currently planned route") + u"</li>"_s +
               u"<li>"_s + tr("Waypoint coordinates") + u"</li>"_s +
               u"</ul>"_s +

               u"<p>"_s +
               tr("The server forwards requests for NOTAMs to a Federal Aviation Administration web service but hides your IP address, so the service will never see it.") + u" "_s +
               tr("The Federal Aviation Administration's web services are operated by the US government.") + u" "_s +
               tr("We do not control the data handling practices of these external services.") + u" "_s +
               tr("Detailed information can be found at <strong>api.faa.gov</strong>.") +
               u"</p>"_s +

               u"<h3>"_s +
               tr("2. Open Glider Network") +
               u"</h3>"_s +

               u"<p>"_s +
               tr("This section applies only if you add a connection to the Open Glider Network. The app never sets up this connection by itself.") + u" "_s +
               tr("As long as the connection is configured, the app communicates with the server <strong>aprs.glidernet.org</strong> to receive traffic data.") +
               u"</p>"_s +

               u"<p>"_s +
               tr("In addition to your device's IP address, the following data items will be sent.") +
               u"</p>"_s +

               u"<ul style='margin-left:-25px;'>"_s +
               u"<li>"_s + tr("Your current location") + u"</li>"_s +
               u"<li>"_s + tr("The center of the map shown in the app, if no recent position is available") + u"</li>"_s +
               u"<li>"_s + tr("The version number of the app and a random identifier") + u"</li>"_s +
               u"</ul>"_s +

               u"<p>"_s +
               tr("The server needs a location in order to send traffic data for the surrounding area.") + u" "_s +
               tr("We do not control the data handling practices of these external services.") + u" "_s +
               tr("Detailed information can be found at <strong>www.glidernet.org</strong>.") +
               u"</p>"_s +

               u"<h3>"_s +
               tr("Other Servers ") +
               u"</h3>"_s +

               u"<p>"_s +
               tr("At the user's request, <strong>Enroute Flight Navigation</strong> may display external websites in an embedded browser window or ask the operating system to open external apps such as Google Maps.") + u" "_s +
               tr("These external sites and apps are beyond our control and may collect their own data.") +
               u"</p>"_s +

               u"<p>"_s +
               tr("Users expect web browsers to follow hyperlinks immediately but may not expect the same behavior elsewhere in the app.") + u" "_s +
               tr("To account for these expectations, <strong>Enroute Flight Navigation</strong> operates as follows.") +
               u"</p>"_s +

               u"<ul style='margin-left:-25px;'>"_s +
               u"<li>"_s + tr("<strong>Embedded Browser Windows</strong>: Clicking a hyperlink is considered authorization to open the external site.") + u"</li>"_s
               u"<li>"_s + tr("<strong>Outside Embedded Browser Windows</strong>: The app will ask for explicit user authorization before opening any external site or app.") + u"</li>"_s
               u"</ul>"_s +

               u"<h3>"_s +
               tr("Flight Recording and Background Location") +
               u"</h3>"_s +

               u"<p>"_s +
               tr("This section applies only if you start flight recording.") + u" "_s +
               tr("Until you stop recording, the app uses your location to detect takeoffs and landings, and to record GPS tracks of your flights.") + u" "_s +
               tr("On mobile devices, it does so also in the background, when you use another app or the screen is off.") +
               u"</p>"_s +

               u"<p>"_s +
               tr("The flight log and the GPS tracks are stored on your device. The app does not send them to any server.") + u" "_s +
               tr("They leave the app only if you export them.") +
               u"</p>"_s +

               u"<p>"_s +
               tr("While the app records in the background, the communication with the servers listed above continues and may include your current location.") +
               u"</p>"_s +

               u"<h3>"_s +
               tr("Responsible") +
               u"</h3>"_s +

               u"<p>"_s +
               u"Stefan Kebekus, Wintererstraße 77, 79104 Freiburg im Breisgau, Germany"_s +
               u"</p>"_s;
    }

    if (name == u"sideView"_s)
    {
        return  u"<p>"_s +
               tr("Vertical airspace boundaries are defined as barometric altitudes, either over QNH or over the standard pressure level.") + u" "_s +
               tr("As a consequence, the geometric altitude of airspaces changes with the weather: Airspaces are typically much lower on cold winter days than they are in summer.") + u" "_s +
               u"</p><p>"_s +
               tr("In order to show your aircraft in relation to airspaces, Enroute Flight Navigation therefore needs to know the barometric altitudes of your aircraft, or equivalently, the static pressure.") + u" "_s +
               tr("This data is currently not available.") + u" "_s +
               u"</p><p>"_s +
               tr("<a href='https://akaflieg-freiburg.github.io/enrouteManual/forward.html#staticpressure'>Consult the manual</a> for more information and for possible solutions.") +
               u"</p>"_s;
    }

    if (name == u":text/whatsnew.html"_s)
    {
        QString result;
        result += u"<p>"_s
                  + tr("Enroute Flight Navigation is now able to keep a flight log and record your flights with their GPS track. "
                    "Start and stop flight recording in the main menu. "
                    "Consult the manual for details.")
                  + u"</p>"_s;
        result += u"<p>"_s
                  + tr("The flight log feature is available in an early beta-test phase. "
                    "Please do report any issues that you may find.")
                  + u"</p>"_s;
        result += u"<p>"_s
                  + tr("We need help with promotional graphics for the app stores and with explainer videos. "
                       "If you are a graphic/video artist and would like to help, then please be in touch.")
                  + u"</p>"_s;
        return result;
    }

    QFile file(name);
    if (file.open(QIODevice::ReadOnly))
    {
        auto content = file.readAll();
        return QString::fromUtf8(content);
    }
    return {};
}


Units::ByteSize Librarian::getStringHashFromRessource(const QString &name)
{
    return qHash(getStringFromRessource(name), (size_t)0);
}


QString Librarian::find(const Navigation::Aircraft& acft)
{
    const QDir dir(directory(Library::Aircraft));

    // Get all files in the directory (no subdirectories)
    const QFileInfoList fileList = dir.entryInfoList({u"*.json"_s}, QDir::Files);
    for (const QFileInfo& fileInfo : fileList)
    {
        Navigation::Aircraft test;
        if (test.loadFromJSON(fileInfo.absoluteFilePath()).isEmpty() && (test == acft))
        {
            return fileInfo.completeBaseName();
        }
    }
    return {};
}


bool Librarian::contains(const QObject* obj)
{
    const auto* route = qobject_cast<const Navigation::FlightRoute*>(obj);
    if (route == nullptr)
    {
        return false;
    }

    // Coordinates of the route. Empty if the route is empty or contains an
    // invalid waypoint; such a route is never reported as being in the library.
    const auto routePath = route->geoPath();
    if (routePath.isEmpty())
    {
        return false;
    }

    const QDir dir(directory(Library::Routes));
    if (!dir.exists())
    {
        return false;
    }

    // Compare against the waypoints as stored in the files, without matching
    // them against the aviation data. That matching (FlightRoute::load) costs
    // one scan over all map waypoints per waypoint and file, which froze the
    // UI for tens of seconds with larger route libraries. The tolerance only
    // absorbs rounding; it is kept tight because a false positive lets the
    // "Clear" action erase the route without confirmation.
    constexpr double toleranceM = 10.0;
    const QFileInfoList fileList = dir.entryInfoList(QDir::Files);
    for (const QFileInfo& fileInfo : fileList)
    {
        QVector<GeoMaps::Waypoint> fileWaypoints;
        if (!Navigation::FlightRoute::readWaypoints(fileInfo.absoluteFilePath(), fileWaypoints).isEmpty())
        {
            continue;
        }

        QList<QGeoCoordinate> filePath;
        filePath.reserve(fileWaypoints.size());
        for (const auto& waypoint : fileWaypoints)
        {
            if (waypoint.isValid())
            {
                filePath.append(waypoint.coordinate());
            }
        }
        if (filePath.size() != routePath.size())
        {
            continue;
        }

        bool equal = true;
        for (qsizetype i = 0; i < routePath.size(); ++i)
        {
            if (routePath[i].distanceTo(filePath[i]) > toleranceM)
            {
                equal = false;
                break;
            }
        }
        if (equal)
        {
            return true;
        }
    }

    return false;
}


auto Librarian::exists(Librarian::Library library, const QString &baseName) -> bool
{
    return QFile::exists(fullPath(library, baseName));
}


auto Librarian::get(Librarian::Library library, const QString &baseName) -> Navigation::FlightRoute *
{
    if (library == Routes)
    {
        auto *route = new Navigation::FlightRoute();
        if (route == nullptr)
        {
            return nullptr;
        }
        auto error = route->load(fullPath(Routes, baseName));
        if (error.isEmpty())
        {
            return route;
        }
        delete route;
        return nullptr;
    }

    return nullptr;
}


auto Librarian::manualLocation() -> QString
{
#if defined(Q_OS_IOS)
    return QCoreApplication::applicationDirPath()+u"/enrouteManual/"_s;
#else
    return QStringLiteral(MANUAL_LOCATION);
#endif
}


auto Librarian::fullPath(Librarian::Library library, const QString &baseName) -> QString
{
    switch (library)
    {
    case Aircraft:
        return directory(library) + u"/"_s + baseName + u".json"_s;
    case Routes:
        return directory(library) + u"/"_s + baseName + u".geojson"_s;
    }
    return {};
}


QString Librarian::import(Librarian::Library library, const QString& fileName, const QString& unmingledFilename)
{
    if (library != Librarian::Routes)
    {
        return u"Importing into libraries other than routs is not yet implemented."_s;
    }

    QString myFileName = fileName;
    if (fileName.startsWith(u"file://"_s))
    {
        myFileName = fileName.mid(7);
    }

    Navigation::FlightRoute route;
    auto errorMsg = route.load(myFileName);
    if (!errorMsg.isEmpty())
    {
        return errorMsg;
    }

    auto baseName = QFileInfo(unmingledFilename).baseName();
    if (baseName.isEmpty() && !myFileName.startsWith(u"content://"_s))
    {
        baseName = QFileInfo(myFileName).baseName();
    }
    if (baseName.isEmpty())
    {
        baseName = route.suggestedFilename();
    }
    auto savePath = fullPath(library, uniqueName(library, baseName));
    errorMsg = route.save(savePath);
    if (!errorMsg.isEmpty())
    {
        return errorMsg;
    }

    GlobalObject::librarian()->model(library)->refresh();
    return {};
}


QString Librarian::checkName(const QString& baseName)
{
    if (baseName.contains(u'/'))
    {
        return tr("The name '%1' contains a slash. Please choose a name without slashes.").arg(baseName);
    }
    return {};
}


QString Librarian::saveAircraft(const QString& baseName, const Navigation::Aircraft& acft)
{
    auto errorMsg = checkName(baseName);
    if (!errorMsg.isEmpty())
    {
        return errorMsg;
    }
    errorMsg = acft.save(fullPath(Aircraft, baseName));
    if (!errorMsg.isEmpty())
    {
        return errorMsg;
    }
    auto* librarian = GlobalObject::librarian();
    librarian->m_aircraftModel->refresh();
    emit librarian->entrySaved(Aircraft, baseName);
    return {};
}


QString Librarian::uniqueName(Librarian::Library library, const QString& baseName)
{
    auto validName = baseName;
    validName.replace(u'/', u'-');
    if (!exists(library, validName))
    {
        return validName;
    }
    for (int i = 1; ; i++)
    {
        auto newBaseName = u"%1 (%2)"_s.arg(validName).arg(i);
        if (!exists(library, newBaseName))
        {
            return newBaseName;
        }
    }
}


void Librarian::remove(Librarian::Library library, const QString& baseName) 
{
    auto* librarian = GlobalObject::librarian();
    if (QFile::remove(fullPath(library, baseName)))
    {
        librarian->model(library)->refresh();
        emit librarian->entryRemoved(library, baseName);
    }
}


QString Librarian::rename(Librarian::Library library, const QString &oldName, const QString &newName)
{
    auto errorMsg = checkName(newName);
    if (!errorMsg.isEmpty())
    {
        return errorMsg;
    }
    QFile file(fullPath(library, oldName));
    if (!file.rename(fullPath(library, newName)))
    {
        return tr("Unable to rename '%1' to '%2': %3").arg(oldName, newName, file.errorString());
    }
    auto* librarian = GlobalObject::librarian();
    librarian->model(library)->refresh();
    emit librarian->entryRenamed(library, oldName, newName);
    return {};
}


auto Librarian::directory(Library library) -> QString
{
    QString path;
    switch (library)
    {
    case Aircraft:
        path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/aircraft"_s;
        break;
    case Routes:
        path = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) + u"/flight routes"_s;
        break;
    }
    QDir().mkpath(path);
    return path;
}


auto Librarian::matches(const QString& text, const QString& filter) -> bool
{
    // Split before simplifying: simplifySpecialChars() removes whitespace, so
    // "EDDF EDDM" would otherwise collapse into one word that never matches.
    return matchesWords(simplifySpecialChars(text), filterWords(filter));
}


auto Librarian::matchesWords(const QString& simplifiedText, const QStringList& words) -> bool
{
    return std::ranges::all_of(words, [&simplifiedText](const QString& word) {
        return simplifiedText.contains(word, Qt::CaseInsensitive);
    });
}


auto Librarian::filterWords(const QString& filter) -> QStringList
{
    QStringList words;
    for (auto const& word : filter.split(u' ', Qt::SkipEmptyParts))
    {
        auto simplified = simplify(word);
        if (!simplified.isEmpty())
        {
            words.append(std::move(simplified));
        }
    }
    return words;
}


auto Librarian::simplify(const QString& string) -> QString
{
    auto const normalized = string.normalized(QString::NormalizationForm_KD);
    QString simplified;
    simplified.reserve(normalized.size());
    for (auto const ch : normalized)
    {
        auto const c = ch.unicode();
        if (((c >= u'a') && (c <= u'z')) || ((c >= u'A') && (c <= u'Z')) || ((c >= u'0') && (c <= u'9')))
        {
            simplified.append(ch);
        }
    }
    return simplified;
}


auto Librarian::simplifySpecialChars(const QString &string) -> QString
{
    auto const it = simplifySpecialChars_cache.constFind(string);
    if (it != simplifySpecialChars_cache.constEnd())
    {
        return *it;
    }

    auto simplified = simplify(string);

    // Bound the cache: every prefix that a user ever types into a filter field
    // becomes a key here.
    if (simplifySpecialChars_cache.size() > 10000)
    {
        simplifySpecialChars_cache.clear();
    }
    simplifySpecialChars_cache.insert(string, simplified);

    return simplified;
}
