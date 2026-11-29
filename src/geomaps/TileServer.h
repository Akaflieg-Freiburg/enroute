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

#pragma once

#include "fileFormats/MBTILES.h"
#include "geomaps/TileHandler.h"

#include <QAbstractHttpServer>
#include <QCoreApplication>
#include <QSharedPointer>


namespace GeoMaps {

/*! \brief HTTP server for mapbox' MBTiles files
 *
 *  This class features a simple HTTP server that serves the following files
 *  to serverUrl()/path. On Android the server listens on a local socket and
 *  the URL has the form unix+http://\<socket name\>; everywhere else it listens
 *  on a TCP port on the loopback interface and the URL has the form
 *  http://127.0.0.1:\<port\>. See the constructor for the reason. The client
 *  side is QNetworkAccessManager, which handles both schemes.
 *
 *  - If path is a file name, the server checks if the file is available in the
 *    resource system of the app and serves that file.
 *  - If path is of the form "flightMap/sprites-night/xyz", the server serves a
 *    night-mode version of the flight map sprite sheet found in the resource
 *    system under "flightMap/sprites/xyz". The JSON files are served
 *    unchanged, the PNG files are recolored for use over the dark map style.
 *  - If path equals "aviationData.geojson", the server returns a GeoJSON
 *    document that contains the full aviation data, as provided by
 *    GlobalObject::geoMapProvider()->geoJSON(). The reply carries a
 *    "Cache-Control: no-cache, must-revalidate" header, because the document
 *    changes with every aviation map update while its URL stays the same, and
 *    the map renderer would otherwise keep rendering a cached copy.
 *  - If path equals the base name of an MBTilesFileSet, then the server returns
 *    a JSON document describing the MBTiles.
 *  - If path equals "baseName/z/x/y.XXX", then the server returns an individual
 *    tile from the tile set.
 *
 *  This server is able to handle several sets of MBTiles files. Each set is
 *  available under a single URL, and the MBTile files in each set are expected
 *  to contain identical metadata. To serve a tile request, the server goes
 *  through the MBTiles files in random order and serves the first tile it can
 *  find. Tiles contained in more than one file need thus to be identical. A
 *  typical use case would be a server that contains to sets of files, one set
 *  with vector tiles containing openstreetmap data and one set with raster data
 *  used for hillshading. Each set contains two MBTiles files, one for Africa
 *  and one for Europe.
 */

class TileServer : public QAbstractHttpServer
{
    Q_OBJECT

public:
    /*! \brief Create a new tile server
     *
     *  The tile server listens on a local socket (Android) or finds a free
     *  port and listens to 127.0.0.1:port (all other platforms). The method
     *  serverUrl() returns the precise Url where the server will be available.
     *
     *  @param parent The standard QObject parent
     */
    explicit TileServer(QObject* parent = nullptr);

    // Standard destructor
    ~TileServer() override = default;



    //
    // Properties
    //

    /*! \brief URL under which this server is presently reachable
     *
     *  The property holds the Url where the server is listening to incoming
     *  connections. This is a string of the form
     *  "unix+http://enroute-tiles-12345" on Android and "http://127.0.0.1:3470"
     *  elsewhere. If the server is not listening to incoming connections, the
     *  string is empty.
     */
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY serverUrlChanged)



    //
    // Getter Methods
    //

    /*! \brief Getter function for the property with the same name
     *
     * @returns Property serverUrl
     */
    [[nodiscard]] QString serverUrl();


public slots:
    /*! \brief Add a new set of tile files
     *
     *  This method adds a new set of tile files, that will be available under
     *  serverUrl()+"/baseName" (typically, this is a URL of the form
     *  'unix+http://enroute-tiles-12345/basename' or
     *  'http://127.0.0.1:3470/basename').
     *
     *  @param baseName The path under which the tiles will be available.
     *
     *  @param MBTilesFiles The name of one or more mbtile files on the disk,
     *  which are expected to conform to the MBTiles Specification 1.3
     *  (https://github.com/mapbox/mbtiles-spec/blob/master/1.3/spec.md). These
     *  files must exist until the file set is removed or the sever is destructed,
     *  or else replies to tile requests will yield undefined results. The tile
     *  files are expected to agree in their metadata, and the metadata
     *  (attribution, description, format, name, minzoom, maxzoom) is read only
     *  from one of the files (a random one, in fact). If a tile is contained in
     *  more than one of the files, the data is expected to be identical in each
     *  of the files.
     */
    void addMbtilesFileSet(const QString& baseName, const QVector<QSharedPointer<FileFormats::MBTILES>>& MBTilesFiles);

    /*! \brief Removes a set of tile files
     *
     *  @param baseName Path of tiles to remove
     */
    void removeMbtilesFileSet(const QString& baseName) {m_tileHandlers.take(baseName);}

    /*! \brief Removes a set of tile files
     *
     *  @param baseName Path of tiles to remove
     */
    void removeMbtilesFileSets() {m_tileHandlers.clear();}


signals:
    /*! \brief Notification signal for the property with the same name */
    void serverUrlChanged();


private:
    Q_DISABLE_COPY_MOVE(TileServer)

    // Implemented pure virtual method from QAbstractHttpServer
    bool handleRequest(const QHttpServerRequest& request, QHttpServerResponder& responder) override;

    // Implemented pure virtual method from QAbstractHttpServer
    void missingHandler(const QHttpServerRequest& request, QHttpServerResponder& responder) override;

#if defined(Q_OS_IOS)
    /*! \brief Restarts the server
     *
     *  This method restarts the server, by closing all TCP connections and then
     *  trying to re-open connections at the same ports. If the ports are no
     *  longer available, new ports are chosen and the property serverUrl
     *  changes.
     *
     *  This method is called on iOS once the application returns from sleep.
     *  That is necessary because iOS silently closes all TCP connection when
     *  the app is in sleeping mode.
     */
    void restart();
#endif

#if defined(Q_OS_ANDROID)
    // Name of the local socket. QLocalServer places simple names in the
    // temporary directory. Lowercase letters, digits, hyphens and dots only,
    // because the name doubles as the host part of the server URL.
    //
    // The name is fixed. Android runs an app in a single process, so there
    // are no parallel instances to keep apart. Android usually kills the app,
    // which leaves the socket file behind; with a fixed name, the next start
    // removes it.
    //
    // The name must start with "localhost.". QNetworkAccessManager asks for a
    // proxy for every URL, including unix+http URLs, and Qt's HTTP code (Qt
    // 6.12: QHttpNetworkConnectionChannel::ensureConnection) dereferences a
    // null pointer when a proxy is set for a connection that runs over a local
    // socket. With any other name, the app crashes on devices with an HTTP
    // proxy in the Android network settings as soon as the map requests its
    // first tile. Qt never looks for a proxy if the host is "localhost" or
    // starts with "localhost.". An application proxy factory is not an
    // alternative: MapLibre calls QNetworkProxyFactory::setUseSystemConfiguration(),
    // which removes it.
    const QString m_socketName {QStringLiteral("localhost.enroute-tiles")};
#endif

    // List of tile handlers
    QMap<QString, QSharedPointer<GeoMaps::TileHandler>> m_tileHandlers;

    // Night-mode sprite sheets, keyed by resource file name of the day-mode
    // original. Computing the recolored PNGs is not free, so they are cached
    // here after the first request. The transform is deterministic, so entries
    // never need to be invalidated.
    QMap<QString, QByteArray> m_nightSprites;

    // Internal variable. Indicates if the app has been suspended.
    // This is used on changes of QGuiApplication::applicationState,
    // to check if the application is currently awaking from sleep,
    // so that the server needs to be restarted (if on iOS).
#if defined(Q_OS_IOS)
    bool suspended = false;
#endif
};

} // namespace GeoMaps
