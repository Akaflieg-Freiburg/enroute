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
#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QSettings>
#include <QStack>
#include <QTemporaryDir>

#include "config.h"
#include "dataManagement/DataManager.h"
#include "fileFormats/CUB.h"
#include "fileFormats/DataFileAbstract.h"
#include "fileFormats/MBTILES.h"
#include "fileFormats/OpenAir.h"
#include "geomaps/VAC.h"

using namespace std::chrono_literals;
using namespace Qt::Literals::StringLiterals;


DataManagement::DataManager::DataManager(QObject* parent) : GlobalObject(parent)
{
    // Delete funny files that might have made their way into our data directory
    cleanDataDirectory();

    // Wire up the Dowloadable object "_maps_json"
    connect(&m_mapList, &DataManagement::Downloadable_SingleFile::fileContentChanged, this, &DataManager::updateDataItemListAndWhatsNew);
    connect(&m_mapList, &DataManagement::Downloadable_SingleFile::fileContentChanged, this, []()
    { QSettings().setValue(QStringLiteral("DataManager/MapListTimeStamp"), QDateTime::currentDateTimeUtc()); });
    connect(&m_mapList, &DataManagement::Downloadable_SingleFile::error, this, [this](const QString & /*unused*/, const QString& message)
    { emit error(message); });

    // Wire up the DownloadableGroup _items
    connect(&m_items, &DataManagement::Downloadable_MultiFile::filesChanged, this, &DataManager::onItemFileChanged);

    m_mapsAndData.add(&m_mapSets);
    m_mapsAndData.add(&m_databases);
}


void DataManagement::DataManager::deferredInitialization()
{    
    // If there is a downloaded maps.json file, we read it.
    updateDataItemListAndWhatsNew();

    // Update maps.json file if that is too old. Check that whenever the app comes forward.
    updateRemoteDataItemListIfOutdated();
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this,
            [this](Qt::ApplicationState state)
            {
                if (state == Qt::ApplicationActive)
                {
                    updateRemoteDataItemListIfOutdated();
                }
            });
}


void DataManagement::DataManager::cleanDataDirectory()
{
    QStringList misnamedFiles;
    QStringList unexpectedFiles;
    QDirIterator fileIterator(m_dataDirectory, QDir::Files, QDirIterator::Subdirectories);
    while (fileIterator.hasNext())
    {
        fileIterator.next();
        if (fileIterator.filePath().endsWith(u".geojson.geojson"_s)
                || fileIterator.filePath().endsWith(u".mbtiles.mbtiles"_s))
        {
            misnamedFiles += fileIterator.filePath();
        }
        if (!fileIterator.filePath().endsWith(u".terrain"_s) &&
                !fileIterator.filePath().endsWith(u".geojson"_s) &&
                !fileIterator.filePath().endsWith(u".mbtiles"_s) &&
                !fileIterator.filePath().endsWith(u".raster"_s) &&
                !fileIterator.filePath().endsWith(u".txt"_s) &&
                !fileIterator.filePath().endsWith(u".vac"_s))
        {
            unexpectedFiles += fileIterator.filePath();
        }

        // Delete aviation map files that are no longer supported, though they existed in earlier versions of this app
        if (fileIterator.filePath().endsWith(u"Ireland and Northern Ireland.terrain"_s) ||
                fileIterator.filePath().endsWith(u"Slowenia.geojson"_s) ||
                fileIterator.filePath().endsWith(u"United Kingdom.geojson"_s) ||
                fileIterator.filePath().endsWith(u"Canada.geojson"_s) ||
                fileIterator.filePath().endsWith(u"United States.geojson"_s))
        {
            unexpectedFiles += fileIterator.filePath();
        }
    }
    foreach (auto misnamedFile, misnamedFiles)
    {
        QFile::rename(misnamedFile, misnamedFile.section('.', 0, -2));
    }
    foreach (auto unexpectedFile, unexpectedFiles)
    {
        QFile::remove(unexpectedFile);
    }

    // Recurse into m_dataDirectory and delete all empty (sub)directories.
    // Also delete directories that became empty because
    // some of its subdirectories got deleted in the process.
    bool directoryDeleted = true;
    while(directoryDeleted)
    {
        directoryDeleted = false;
        QStack<QString> stack;
        stack.push(m_dataDirectory);

        while (!stack.isEmpty()) {
            const QString currentPath = stack.pop();
            const QDir dir(currentPath);

            if (dir.exists()) {
                const QFileInfoList entries = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot);
                for (const QFileInfo& entry : entries)
                {
                    stack.push(entry.filePath());
                }

                if (dir.entryList(QDir::NoDotAndDotDot | QDir::AllEntries).isEmpty())
                {
                    dir.rmdir(currentPath);
                    directoryDeleted = true;
                }
            }
        }
    }
}


QString DataManagement::DataManager::import(const QString& fileName, const QString& newName)
{
    auto localFile = FileFormats::DataFileAbstract::openFileURL(fileName);

    FileFormats::MBTILES mbtiles(localFile->fileName());
    switch(mbtiles.format())
    {
    case FileFormats::MBTILES::Raster:
        return saveImportedFile(importFileName(newName, Downloadable_Abstract::BaseMapRaster), *localFile);
    case FileFormats::MBTILES::Vector:
        return saveImportedFile(importFileName(newName, Downloadable_Abstract::BaseMapVector), *localFile);
    case FileFormats::MBTILES::Unknown:
        break;
    }
    return tr("Unable to recognize map file format.");
}


bool DataManagement::DataManager::importExists(const QString& name, DataManagement::Downloadable_Abstract::ContentType contentType) const
{
    return QFile::exists(importFileName(name, contentType));
}


QString DataManagement::DataManager::importOpenAir(const QString& fileName, const QString& newName)
{
    QStringList errors;
    QStringList warnings;
    auto json = FileFormats::OpenAir::parse(fileName, errors, warnings);
    return saveAirspaceJson(json, errors, newName);
}


QString DataManagement::DataManager::importCub(const QString& fileName, const QString& newName)
{
    QStringList errors;
    QStringList warnings;
    auto json = FileFormats::CUB::parse(fileName, errors, warnings);
    return saveAirspaceJson(json, errors, newName);
}


QString DataManagement::DataManager::saveAirspaceJson(const QJsonDocument& json, const QStringList& errors, const QString& newName)
{
    if (!errors.isEmpty())
    {
        QString info;
        info += u"<p>"_s + tr("Errors") + u"</p>"_s;
        info += u"<ul style='margin-left:-25px;'>"_s;
        foreach(auto error, errors)
        {
            info += u"<li>"_s + error + u"</li>"_s;
        }
        info += u"</ul>"_s;
        return info;
    }

    QBuffer buffer;
    buffer.setData(json.toJson());
    return saveImportedFile(importFileName(newName, Downloadable_Abstract::AviationMap), buffer);
}


QString DataManagement::DataManager::importFileName(const QString& name, DataManagement::Downloadable_Abstract::ContentType contentType) const
{
    // The name is entered by the user; never let it escape the directory. A
    // slash is an ordinary character here, not a path separator. Files whose
    // name starts with a dot are hidden and would not appear in the library.
    auto safeName = GeoMaps::VAC::safeFileName(QString(name).replace(u'/', u'_'));
    if (safeName.isEmpty() || safeName.startsWith(u'.'))
    {
        safeName.prepend(u'_');
    }

    QString suffix;
    switch(contentType)
    {
    case Downloadable_Abstract::BaseMapRaster:
        suffix = u".raster"_s;
        break;
    case Downloadable_Abstract::BaseMapVector:
        suffix = u".mbtiles"_s;
        break;
    default:
        suffix = u".geojson"_s;
        break;
    }
    return m_dataDirectory + u"/Unsupported/"_s + safeName + suffix;
}


QString DataManagement::DataManager::saveImportedFile(const QString& fileName, QIODevice& content)
{
    auto path = QFileInfo(fileName).path();
    if (!QDir().mkpath(path))
    {
        return tr("Unable to create directory '%1'.").arg(path);
    }

    // The full path is too long for the screen of a phone
    auto errorMessage = [&fileName](const QString& reason)
    {
        return tr("Error writing file '%1': %2.").arg(QFileInfo(fileName).fileName(), reason);
    };

    // If the file exists, find the item that manages it. Compare with
    // QFileInfo, because the file system might ignore upper and lower case.
    Downloadable_SingleFile* item = nullptr;
    if (QFile::exists(fileName))
    {
        const auto downloadables = m_items.downloadables();
        for (auto* downloadable : downloadables)
        {
            auto* singleFile = qobject_cast<Downloadable_SingleFile*>(downloadable);
            if ((singleFile != nullptr) && (QFileInfo(singleFile->fileName()) == QFileInfo(fileName)))
            {
                item = singleFile;
                break;
            }
        }
    }

    // Write the new content to a temporary file, which is discarded on error.
    // A previous file of the same name is left untouched until all data has
    // been written.
    QSaveFile newFile(item != nullptr ? item->fileName() : fileName);
    if (!content.isOpen() && !content.open(QIODeviceBase::ReadOnly))
    {
        return errorMessage(content.errorString());
    }
    if (!newFile.open(QIODeviceBase::WriteOnly))
    {
        return errorMessage(newFile.errorString());
    }
    constexpr qint64 chunkSize = 1024*1024;
    while (!content.atEnd())
    {
        const auto chunk = content.read(chunkSize);
        if (chunk.isEmpty())
        {
            return errorMessage(content.errorString());
        }
        // If the disk is full, the first call to write() might store part of the
        // data without setting an error. Only the next call tells the reason.
        for (qsizetype written = 0; written < chunk.size(); )
        {
            const auto bytes = newFile.write(chunk.constData() + written, chunk.size() - written);
            if (bytes <= 0)
            {
                return errorMessage(newFile.errorString());
            }
            written += bytes;
        }
    }

    // Put the new file in place, under the same lock that the aviation data
    // loader and the map downloader use. The item tells the rest of the app
    // that the content of an existing file has changed.
    QString error;
    bool ok = false;
    if (item != nullptr)
    {
        ok = item->replaceFile(newFile, &error);
    }
    else
    {
        QLockFile lockFile(fileName + u".lock"_s);
        lockFile.lock();
        ok = newFile.commit();
        error = newFile.errorString();
        lockFile.unlock();
    }
    updateDataItemListAndWhatsNew();
    if (!ok)
    {
        return errorMessage(error);
    }
    return {};
}


void DataManagement::DataManager::onItemFileChanged()
{
    auto items = m_items.downloadables();
    foreach (auto geoMapPtrX, items)
    {
        auto* geoMapPtr = qobject_cast<DataManagement::Downloadable_SingleFile*>(geoMapPtrX);
        if (geoMapPtr == nullptr)
        {
            continue;
        }
        if (geoMapPtr->url().isValid())
        {
            continue;
        }
        if (geoMapPtr->hasFile())
        {
            continue;
        }

        // Ok, we found an unsupported map without local file. Let's get rid of
        // that.
        m_items.remove(geoMapPtr);
        delete geoMapPtr;
        QTimer::singleShot(100ms, this, &DataManagement::DataManager::updateDataItemListAndWhatsNew);
    }
}


DataManagement::Downloadable_SingleFile* DataManagement::DataManager::createOrRecycleItem(const QUrl& url, const QString& localFileName, const QGeoRectangle& bBox)
{
    // If a data item with the given local file name and the given URL already exists,
    // update that remoteFileDate and remoteFileSize of that element, annd delete its
    // entry in oldMaps
    foreach (auto mapPtrX, m_items.downloadables())
    {
        auto* mapPtr = qobject_cast<DataManagement::Downloadable_SingleFile*>(mapPtrX);
        if (mapPtr == nullptr)
        {
            continue;
        }
        if ((mapPtr->fileName() == localFileName) && (mapPtr->url() == url))
        {
            return mapPtr;
        }
    }

    // Construct a new downloadable object and add to appropriate groups
    auto* downloadable = new DataManagement::Downloadable_SingleFile(url, localFileName, bBox, this);
    downloadable->setObjectName(localFileName.section(QStringLiteral("/"), -1, -1).section(QStringLiteral("."), 0, -2));
    if (localFileName.endsWith(u"geojson"_s) ||
            localFileName.endsWith(u"mbtiles"_s) ||
            localFileName.endsWith(u"raster"_s) ||
            localFileName.endsWith(u"terrain"_s) ||
            localFileName.endsWith(u".vac"_s))
    {
        if (url.isValid())
        {
            downloadable->setSection(url.path().section(QStringLiteral("/"), -2, -2));
        }
        else
        {
            // The noops tag "<a name>" guarantees that this section will come first alphabetically
            downloadable->setSection(u"<a name>"_s + tr("Manually Imported"));
        }

        bool hasMapSet = false;
        foreach(auto mapSetX, m_mapSets.downloadables())
        {
            auto* mapSet = qobject_cast<DataManagement::Downloadable_MultiFile*>(mapSetX);
            if (mapSet == nullptr)
            {
                continue;
            }
            if ((mapSet->objectName() == downloadable->objectName()) && (mapSet->sectionUnmasked() == downloadable->sectionUnmasked()))
            {
                mapSet->add(downloadable);
                hasMapSet = true;
                break;
            }
        }
        if (!hasMapSet)
        {
            auto* newMapSet = new DataManagement::Downloadable_MultiFile(Downloadable_MultiFile::MultiUpdate, this);
            newMapSet->add(downloadable);
            m_mapSets.add(newMapSet);
        }
    }

    m_items.add(downloadable);
    if (localFileName.endsWith(u"terrain"_s))
    {
        m_terrainMaps.add(downloadable);
    }
    if (localFileName.endsWith(u"geojson"_s))
    {
        m_aviationMaps.add(downloadable);
    }
    if (localFileName.endsWith(u"raster"_s))
    {
        m_baseMapsRaster.add(downloadable);
        m_baseMaps.add(downloadable);
    }
    if (localFileName.endsWith(u"mbtiles"_s))
    {
        m_baseMapsVector.add(downloadable);
        m_baseMaps.add(downloadable);
    }
    if (localFileName.endsWith(u"txt"_s))
    {
        m_databases.add(downloadable);
    }
    if (localFileName.endsWith(u".vac"_s))
    {
        m_vacCollections.add(downloadable);
    }
    return downloadable;
}


void DataManagement::DataManager::updateDataItemListAndWhatsNew()
{
    if (!m_mapList.hasFile())
    {
        return;
    }

    // Get List of file in the directory
    QList<QString> files;
    QDirIterator fileIterator(m_dataDirectory, QDir::Files, QDirIterator::Subdirectories);
    while (fileIterator.hasNext())
    {
        fileIterator.next();
        files.append(fileIterator.filePath());
    }

    // List of maps as we have them now
    auto oldMaps = m_items.downloadables();

    // To begin, we handle the maps described in the maps.json file. If these
    // maps were already present in the old list, we re-use them. Otherwise, we
    // create new Downloadable objects.
    QJsonParseError parseError{};
    auto doc = QJsonDocument::fromJson(m_mapList.fileContent(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        return;
    }

    auto top = doc.object();

    // Prepare strings to check if the present version
    auto minVersionString = top.value(QStringLiteral("minAppVersion")).toString();
    QString currentVersionString(QStringLiteral(ENROUTE_VERSION_STRING));
    { // Ensure that strings have the format xx.yy.zz
        if ((minVersionString.size() >= 2) && (minVersionString[1] == '.'))
        {
            minVersionString.prepend('0');
        }
        if ((minVersionString.size() >= 5) && (minVersionString[4] == '.'))
        {
            minVersionString.insert(3, '0');
        }
        if (minVersionString.size() < 8)
        {
            minVersionString.insert(6, '0');
        }
        if (currentVersionString[1] == '.')
        {
            currentVersionString.prepend('0');
        }
        if (currentVersionString[4] == '.')
        {
            currentVersionString.insert(3, '0');
        }
        if (currentVersionString.size() < 8)
        {
            currentVersionString.insert(6, '0');
        }
    }

    if (minVersionString > currentVersionString)
    {
        if (!m_appUpdateRequired)
        {
            m_appUpdateRequired = true;
            emit appUpdateRequiredChanged();
        }
    }
    else
    {
        if (m_appUpdateRequired)
        {
            m_appUpdateRequired = false;
            emit appUpdateRequiredChanged();
        }

        auto baseURL = top.value(QStringLiteral("url")).toString();
        for (const auto &map : top.value(QStringLiteral("maps")).toArray())
        {
            auto obj = map.toObject();
            auto mapFileName = obj.value(QStringLiteral("path")).toString();

            // The path comes from the server. Reject anything that would
            // leave the data directory.
            auto localFileName = QDir::cleanPath(m_dataDirectory + u"/"_s + mapFileName);
            if (mapFileName.isEmpty() || !localFileName.startsWith(QDir::cleanPath(m_dataDirectory) + u"/"_s))
            {
                qWarning() << "Ignoring map with invalid path" << mapFileName;
                continue;
            }
            auto mapUrlName = baseURL + u"/"_s + mapFileName;

            QUrl const mapUrl(mapUrlName);
            auto fileModificationDateTime = QDateTime::fromString(obj.value(QStringLiteral("time")).toString(), QStringLiteral("yyyyMMdd"));
            qint64 fileSize = 0;
            {
                auto size = obj.value(QStringLiteral("size")).toDouble();
                if (!qIsNaN(size))
                {
                    fileSize = qRound64(size);
                }
            }

            QGeoRectangle bbox;
            if (obj.contains(u"bbox"_s))
            {
                auto bboxData = obj.value(u"bbox"_s).toArray();
                auto left = bboxData.at(0).toDouble();
                auto bottom = bboxData.at(1).toDouble();

                auto right = bboxData.at(2).toDouble();
                auto top = bboxData.at(3).toDouble();
                bbox.setTopLeft( {top, left} );
                bbox.setBottomRight( {bottom, right} );
            }

            auto* downloadable = createOrRecycleItem(mapUrl, localFileName, bbox);
            oldMaps.removeAll(downloadable);
            downloadable->setRemoteFileDate(fileModificationDateTime);
            downloadable->setRemoteFileSize(fileSize);

            files.removeAll(localFileName);
        }
    }

    // Next, we create or recycle items for all files that that we have found in the directory.
    foreach (auto localFileName, files)
    {
        auto *downloadable = createOrRecycleItem(QUrl(), localFileName, {});
        oldMaps.removeAll(downloadable);
        downloadable->setObjectName(localFileName.section(QStringLiteral("/"), -1, -1));
    }
    qDeleteAll(oldMaps);

    // Delete empty map sets
    QVector<DataManagement::Downloadable_MultiFile*> dump;
    foreach (auto mapSetX, m_mapSets.downloadables())
    {
        auto* mapSet = qobject_cast<DataManagement::Downloadable_MultiFile*>(mapSetX);
        if (mapSet == nullptr)
        {
            continue;
        }
        if (mapSet->downloadables().isEmpty())
        {
            dump << mapSet;
        }

    }
    foreach(auto mapSet, dump)
    {
        m_mapSets.remove(mapSet);
        mapSet->deleteLater();
    }


    // Update the whatsNew property
    auto newWhatsNew = top.value(QStringLiteral("whatsNew")).toString();
    if (!newWhatsNew.isEmpty() && (newWhatsNew != m_whatsNew))
    {
        m_whatsNew = newWhatsNew;
        emit whatsNewChanged();
    }
}


void DataManagement::DataManager::updateRemoteDataItemListIfOutdated()
{
    // If the last update is more than one day ago, automatically initiate an
    // update, so that maps stay at least roughly current.
    auto lastUpdate = QSettings().value(QStringLiteral("DataManager/MapListTimeStamp"), QDateTime()).toDateTime();
    if (!lastUpdate.isValid() || (qAbs(lastUpdate.daysTo(QDateTime::currentDateTime()) > 0)))
    {
        m_mapList.startDownload();
    }
}
