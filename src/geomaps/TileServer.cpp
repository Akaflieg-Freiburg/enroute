/***************************************************************************
 *   Copyright (C) 2019-2024 by Stefan Kebekus                             *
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

#include <QBuffer>
#include <QDebug>
#include <QDir>
#include <QGuiApplication>
#include <QHttpHeaders>
#include <QHttpServerRequest>
#include <QHttpServerResponder>
#include <QImage>
#include <QLocalServer>
#include <QTcpServer>

#include "TileServer.h"
#include "geomaps/GeoMapProvider.h"

using namespace Qt::Literals::StringLiterals;


namespace {

// Name of the local socket that the server listens on under Android.
// QLocalServer places simple names in the temporary directory. Lowercase
// letters, digits, hyphens and dots only, because the name doubles as the host
// part of the server URL.
//
// The name is fixed. Android runs an app in a single process, so there are no
// parallel instances to keep apart. Android usually kills the app, which leaves
// the socket file behind; with a fixed name, the next start removes it.
//
// The name must start with "localhost.". QNetworkAccessManager asks for a proxy
// for every URL, including unix+http URLs, and Qt's HTTP code (Qt 6.12:
// QHttpNetworkConnectionChannel::ensureConnection) dereferences a null pointer
// when a proxy is set for a connection that runs over a local socket. With any
// other name, the app crashes on devices with an HTTP proxy in the Android
// network settings as soon as the map requests its first tile. Qt never looks
// for a proxy if the host is "localhost" or starts with "localhost.". An
// application proxy factory is not an alternative: MapLibre calls
// QNetworkProxyFactory::setUseSystemConfiguration(), which removes it.
//
// The name must be short. Qt accepts socket paths of up to 106 bytes, and the
// path is the temporary directory, a slash and the name. If the app is stored
// on an SD card that Android uses as internal storage, the temporary directory
// is /mnt/expand/<UUID, 36 bytes>/user/<user ID>/de.akaflieg_freiburg.enroute/cache.
// That is 90 bytes for the user ID 0 and 92 bytes for user IDs with three
// digits, which leaves 13 bytes for the name. With a longer name, the server
// cannot listen on the local socket (issue #702).
constexpr auto socketName = "localhost.t"_L1;
static_assert(socketName.size() <= 13, "The socket name is too long for apps stored on an SD card, see the comment above.");

} // namespace


// Night-mode version of a sprite sheet PNG from the resource system. Two-part
// transform, following the night-mode conventions established in FlightMap.qml
// and Global.qml: colors with little saturation (the white icon halos, dark
// glyphs) have their brightness flipped, like the label and halo colors on the
// moving map; saturated colors are muted, calibrated so that the icon hues
// #1000b0 and #ff0000 land near the night-mode airspace hues of Global.qml.
// The two regimes are blended by saturation, so that anti-aliasing pixels do
// not produce seams.
static QByteArray nightVersionOf(const QString& fileName)
{
    QImage image(fileName);
    image.convertTo(QImage::Format_ARGB32);

    for (int y = 0; y < image.height(); ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            const QColor color = QColor::fromRgb(line[x] | 0xFF000000U);

            const qreal vFlipped = 0.88 * (1.0 - color.valueF());
            const qreal vMuted = 0.45 + 0.4 * color.valueF();
            const qreal saturation = color.saturationF();
            const qreal value = (1.0 - saturation) * vFlipped + saturation * vMuted;

            const auto newColor = QColor::fromHsvF(qMax(color.hsvHueF(), 0.0), 0.55 * saturation, value);
            line[x] = (line[x] & 0xFF000000U) | (newColor.rgb() & 0x00FFFFFFU);
        }
    }

    QByteArray result;
    QBuffer buffer(&result);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return result;
}


GeoMaps::TileServer::TileServer(QObject* parent)
    : QAbstractHttpServer(parent)
{
    // The server hands out map tiles, aviation data and Qt resources to the map
    // renderer in this process only and must not be reachable from the local
    // network.
    bool isListening = false;
#if defined(Q_OS_ANDROID)
    // Serve over a local socket (Unix domain socket) rather than over TCP on
    // the loopback interface. Android's per-app firewall (restricted networking
    // mode, battery saver, the vendor "mobile data"/"Wi-Fi" toggles) drops
    // loopback TCP traffic together with everything else once it decides that
    // the app may not use the network, which left the map blank on phones
    // without a network connection (issue #440). Local sockets are not subject
    // to that firewall. QNetworkAccessManager, and thus MapLibre, reaches the
    // server through URLs of the form unix+http://<socket name>/path.
    isListening = listenOnLocalSocket();
#endif
    if (!isListening)
    {
        // Listen on the loopback interface. All platforms but Android do this
        // in the first place. A local socket is not an option there:
        // QLocalServer places the socket file in the temporary directory, and
        // inside an iOS app container that path exceeds the 104-byte limit for
        // Unix socket paths, so listen() fails and the map stays blank. None of
        // these platforms has a per-app firewall that drops loopback traffic.
        //
        // On Android, this is the fallback if the server cannot listen on the
        // local socket. The map is then blank on devices whose firewall drops
        // loopback traffic, but it works on all others. Without the fallback,
        // the map would be blank on every device (issue #702).
        auto* tcpServer = new QTcpServer();
        tcpServer->listen(QHostAddress::LocalHost);
        bind(tcpServer);
    }

#if defined(Q_OS_IOS)
    connect(qGuiApp,
            &QGuiApplication::applicationStateChanged,
            this,
            [this](Qt::ApplicationState state)
            {
                if (state == Qt::ApplicationSuspended)
                {
                    suspended = true;
                    return;
                }
                if (suspended && (state == Qt::ApplicationActive))
                {
                    suspended = false;
                    restart();
                }
            });
#endif
}


void GeoMaps::TileServer::addMbtilesFileSet(const QString& baseName, const QVector<QSharedPointer<FileFormats::MBTILES>>& MBTilesFiles)
{
    QString const URL = serverUrl()+"/"+baseName;
    auto* handler = new TileHandler(MBTilesFiles, URL);
    m_tileHandlers[baseName] = QSharedPointer<GeoMaps::TileHandler>(handler);
}


QString GeoMaps::TileServer::serverUrl()
{
    // Local socket. Only Android has one.
    for (auto* localServer : localServers())
    {
        if ((localServer != nullptr) && localServer->isListening())
        {
            return u"unix+http://"_s + localServer->serverName();
        }
    }

    // TCP port on the loopback interface
    auto ports = serverPorts();
    if (ports.isEmpty())
    {
        return {};
    }
    return QStringLiteral("http://127.0.0.1:%1").arg(QString::number(ports[0]));
}


// Private Methods

bool GeoMaps::TileServer::handleRequest(const QHttpServerRequest& request, QHttpServerResponder& responder)
{
    auto path = request.url().path();
    auto pathElements = path.split('/', Qt::SkipEmptyParts);

    //
    // Paranoid safety check
    //
    if (pathElements.isEmpty())
    {
        return false;
    }

    //
    // GeoJSON with aviation data
    //
    if (path.endsWith(u"aviationData.geojson"_s))
    {
        // The data behind this URL changes with every aviation map update, while
        // the URL stays the same for the lifetime of the app. MapLibre keeps
        // replies in a persistent cache and, without a must-revalidate directive,
        // renders the stale copy on the next map reload and never replaces it
        // with the fresh one. Tell it to revalidate instead.
        QHttpHeaders headers;
        headers.append(QHttpHeaders::WellKnownHeader::ContentType, u"application/json"_s);
        headers.append(QHttpHeaders::WellKnownHeader::CacheControl, u"no-cache, must-revalidate"_s);
        responder.write(GlobalObject::geoMapProvider()->geoJSON(), headers);
        return true;
    }

    //
    // Night-mode sprite sheet, recolored on the fly from the day-mode sprite
    // sheet in the resource system
    //
    if (path.startsWith(u"/flightMap/sprites-night/"_s))
    {
        QString dayPath = ":"+path;
        dayPath.replace(u"/sprites-night/"_s, u"/sprites/"_s);
        if (!QFile::exists(dayPath))
        {
            return false;
        }
        if (path.endsWith(u".json"_s))
        {
            // The sprite geometry does not change, only the PNGs do
            responder.write(new QFile(dayPath), "application/json");
            return true;
        }
        if (path.endsWith(u".png"_s))
        {
            auto& nightSprite = m_nightSprites[dayPath];
            if (nightSprite.isEmpty())
            {
                nightSprite = nightVersionOf(dayPath);
            }
            responder.write(nightSprite, "image/png");
            return true;
        }
        return false;
    }

    //
    // File from resource system
    //
    if (QFile::exists(":"+path))
    {
        auto* file = new QFile(":"+path);
        responder.write(file, "application/octet-stream");
        return true;
    }

    //
    // Tile data
    //
    if (m_tileHandlers.contains(pathElements[0]))
    {
        auto tileHandler = m_tileHandlers.value(pathElements[0]);
        if (tileHandler == nullptr)
        {
            return false;
        }
        pathElements.remove(0);
        return tileHandler->process(&responder, pathElements);
    }

    //
    // Request not parsed
    //
    return false;
}


void GeoMaps::TileServer::missingHandler(const QHttpServerRequest& request, QHttpServerResponder& responder)
{
    Q_UNUSED(request)
    responder.write(QHttpServerResponder::StatusCode::NotFound);
}


bool GeoMaps::TileServer::listenOnLocalSocket()
{
    // Earlier versions used other socket names: "enroute-tiles-<PID>" and
    // "localhost.enroute-tiles-<PID>". The PID changes with every start, so
    // every killed app left a socket file of its own behind. Remove these
    // leftovers. The temporary directory belongs to the app alone.
    QDir tempDir(QDir::tempPath());
    const auto leftovers = tempDir.entryList({u"enroute-tiles-*"_s, u"localhost.enroute-tiles*"_s}, QDir::System);
    for (const auto& leftover : leftovers)
    {
        tempDir.remove(leftover);
    }

    auto* localServer = new QLocalServer();
    QLocalServer::removeServer(socketName);
    localServer->setSocketOptions(QLocalServer::UserAccessOption);
    if (localServer->listen(socketName) && bind(localServer))
    {
        return true;
    }
    qWarning() << "TileServer: cannot listen on local socket" << socketName << "in" << QDir::tempPath() << localServer->errorString();
    delete localServer;
    return false;
}


#if defined(Q_OS_IOS)
void GeoMaps::TileServer::restart()
{
    bool serverPortChanged = false;
    foreach (auto _server, servers())
    {
        if (_server == nullptr)
        {
            continue;
        }
        auto port = _server->serverPort();
        _server->close();
        auto success = _server->listen(QHostAddress(QStringLiteral("127.0.0.1")), port);
        if (!success)
        {
            _server->listen(QHostAddress(QStringLiteral("127.0.0.1")));
            serverPortChanged = true;
        }
    }

    if (serverPortChanged)
    {
        // The TileJSON documents served by the tile handlers contain the
        // server URL. Bring them up to date.
        auto URL = serverUrl();
        for (auto iter = m_tileHandlers.cbegin(); iter != m_tileHandlers.cend(); ++iter)
        {
            if (iter.value().isNull())
            {
                continue;
            }
            iter.value()->setBaseURL(URL + "/" + iter.key());
        }
        emit serverUrlChanged();
    }
}
#endif

