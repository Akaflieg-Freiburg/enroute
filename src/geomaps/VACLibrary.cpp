/***************************************************************************
 *   Copyright (C) 2024-2025 by Stefan Kebekus                             *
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
#include <QBuffer>
#include <QDebug>
#include <QDirIterator>
#include <QGeoRectangle>
#include <QImage>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTimer>
#include <algorithm>

#include "Librarian.h"
#include "VACLibrary.h"
#include "dataManagement/DataManager.h"
#include "fileFormats/DataFileAbstract.h"
#include "fileFormats/TripKit.h"
#include "fileFormats/VACCollection.h"



//
// Constructor and destructor
//

GeoMaps::VACLibrary::VACLibrary(QObject *parent)
    : QAbstractListModel(parent)
{
    // Restore previously saved VAC library
    QFile dataFile(m_dataFileName);
    if (dataFile.open(QIODeviceBase::ReadOnly))
    {
        QDataStream dataStream(&dataFile);
        QVector<GeoMaps::VAC> vacs;
        dataStream >> vacs;
        setManualVacs(vacs);
    }

    // Compute the model rows and the derived properties for the initial
    // content. Later changes go through setManualVacs() and
    // setCollectionVacs().
    rebuildRows();

    // Wire up: Save library whenever the content changes
    connect(this, &GeoMaps::VACLibrary::vacsChanged, this, &GeoMaps::VACLibrary::save, Qt::QueuedConnection);

    // Call the janitor as soon as we have some time
    QTimer::singleShot(0, this, &GeoMaps::VACLibrary::janitor);

    // Wire up: watch the VAC collections managed by the DataManager. The timer
    // compresses multiple change notifications into a single update.
    m_updateCollectionsTimer.setSingleShot(true);
    m_updateCollectionsTimer.setInterval(0);
    connect(&m_updateCollectionsTimer, &QTimer::timeout, this, &GeoMaps::VACLibrary::updateCollections);
    QTimer::singleShot(0, this, [this]() {
        auto* vacCollections = GlobalObject::dataManager()->vacCollections();
        connect(vacCollections, &DataManagement::Downloadable_Abstract::filesChanged,
                &m_updateCollectionsTimer, qOverload<>(&QTimer::start));
        connect(vacCollections, &DataManagement::Downloadable_Abstract::fileContentChanged_delayed,
                &m_updateCollectionsTimer, qOverload<>(&QTimer::start));
        updateCollections();
    });
}

GeoMaps::VACLibrary::~VACLibrary()
{
    save();
}



//
// Model API
//

int GeoMaps::VACLibrary::rowCount(const QModelIndex& parent) const
{
    if (parent.isValid())
    {
        return 0;
    }
    return static_cast<int>(m_rows.size());
}

QVariant GeoMaps::VACLibrary::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || (index.row() < 0) || (index.row() >= m_rows.size()))
    {
        return {};
    }

    auto const& vac = m_rows.at(index.row());
    switch (role)
    {
    case VacRole:
        return QVariant::fromValue(vac);
    case NameRole:
    case Qt::DisplayRole:
        return vac.name;
    case SectionRole:
        return vac.section();
    case CenterRole:
        return QVariant::fromValue(vac.center());
    default:
        return {};
    }
}

QHash<int, QByteArray> GeoMaps::VACLibrary::roleNames() const
{
    return {{VacRole, "vac"}, {NameRole, "name"}, {SectionRole, "section"}, {CenterRole, "center"}};
}



//
// Methods
//

void GeoMaps::VACLibrary::clear()
{
    auto vacs = m_vacs;
    if (vacs.isEmpty())
    {
        return;
    }
    foreach(auto vac, vacs)
    {
        QFile::remove(vac.fileName);
    }
    setManualVacs({});
}

GeoMaps::VAC GeoMaps::VACLibrary::get(const QString& name)
{
    foreach(auto vac, m_vacs)
    {
        if (vac.name == name)
        {
            return vac;
        }
    }
    foreach(auto vac, m_collectionVacs)
    {
        if (vac.name == name)
        {
            return materialize(vac);
        }
    }
    return {};
}

QString GeoMaps::VACLibrary::importTripKit(const QString& fileName)
{
    // Open Trip Kit
    FileFormats::TripKit tripKit(fileName);
    if (!tripKit.isValid())
    {
        return tr("Unable to open TripKit file <strong>%1</strong>. Error: %2.").arg(fileName, tripKit.error());
    }

    // Create directory
    QDir const dir;
    dir.mkpath(m_vacDirectory);

    // Unpack the VACs into m_vacDirectory. Work on a local copy and write
    // the property once at the end: every write would re-sort the list and
    // notify all observers.
    auto size = tripKit.numCharts();
    int successfulImports = 0;
    auto vacs = m_vacs;
    for(auto idx=0; idx<size; idx++)
    {
        emit importTripKitStatus((double)idx/(double)size);
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);

        auto vac = tripKit.extract(m_vacDirectory, idx);
        if (!vac.isValid())
        {
            continue;
        }
        vacs.removeIf([&vac](const GeoMaps::VAC& other) { return other.name == vac.name; });
        vacs.append(vac);
        successfulImports++;
    }
    setManualVacs(vacs);
    emit importTripKitStatus(1.0);

    if (successfulImports == 0)
    {
        return tr("Error reading TripKit: No charts imported.");
    }
    if (successfulImports < size)
    {
        return tr("Error reading TripKit: Some charts could not be imported. Charts imported: %1 of %2.").arg(successfulImports).arg(size);
    }

    return {};
}

QString GeoMaps::VACLibrary::importVAC(GeoMaps::VAC vac)
{
    // Download content URL if necessary, get name of the downloaded file
    auto _file = FileFormats::DataFileAbstract::openFileURL(vac.fileName);
    auto _fileName = _file->fileName();

    // Check input data
    if (!_file->exists())
    {
        return tr("Input file <strong>%1</strong> does not exist.").arg(_fileName);
    }
    if (!vac.isValid())
    {
        return tr("Input file <strong>%1</strong> does not contain a valid chart.").arg(_fileName);
    }
    QImage const image(_fileName);
    if (image.isNull())
    {
        return tr("Unable to read raster image data from the input file <strong>%1</strong>.").arg(_fileName);
    }

    QString const newFileName = absolutePathForVac(vac);

    // If the image file is already in its proper place in the VAC directory
    // (e.g. when the janitor re-imports an orphaned chart), then deleting and
    // re-copying would destroy the file: remove(vac.name) deletes the files
    // of same-named library entries, which point to exactly this location.
    // Only update the library entries in that case.
    if (_fileName == newFileName)
    {
        vac.fileName = newFileName;
        auto vacs = m_vacs;
        vacs.removeIf([&vac](const GeoMaps::VAC& other) { return other.name == vac.name; });
        vacs.append(vac);
        setManualVacs(vacs);
        return {};
    }

    // Write the file into the VAC directory atomically, so that a failed
    // write cannot leave a truncated chart behind. The previously installed
    // chart with the same name is removed only after the replacement has been
    // written successfully, so that a failed import (e.g. disk full) does not
    // destroy the old, usable chart.
    QDir const dir;
    dir.mkpath(m_vacDirectory);
    QByteArray imageData;
    if (_fileName.endsWith(u".webp"_s))
    {
        QFile inputFile(_fileName);
        if (!inputFile.open(QIODeviceBase::ReadOnly))
        {
            return tr("Error: Unable to copy the VAC file <strong>%1</strong> to destination <strong>%2</strong>.").arg(_fileName, newFileName);
        }
        imageData = inputFile.readAll();
    }
    else
    {
        QBuffer buffer(&imageData);
        buffer.open(QIODeviceBase::WriteOnly);
        if (!image.save(&buffer, "WEBP"))
        {
            return tr("Error: Unable to write the VAC file <strong>%1</strong>.").arg(newFileName);
        }
    }
    QString error;
    if (!FileFormats::DataFileAbstract::saveFileAtomically(newFileName, imageData, &error))
    {
        return tr("Error: Unable to write the VAC file <strong>%1</strong>: %2").arg(newFileName, error);
    }

    // Replace all existing VACs with the new name. Delete their image files,
    // unless the new chart has just been written to that very location.
    vac.fileName = newFileName;
    auto vacs = m_vacs;
    foreach (auto oldVac, vacs)
    {
        if ((oldVac.name == vac.name) && (oldVac.fileName != newFileName))
        {
            QFile::remove(oldVac.fileName);
        }
    }
    vacs.removeIf([&vac](const GeoMaps::VAC& other) { return other.name == vac.name; });
    vacs.append(vac);
    setManualVacs(vacs);

    return {};
}

GeoMaps::VAC GeoMaps::VACLibrary::materialize(const GeoMaps::VAC& vac)
{
    if (vac.collection.isEmpty())
    {
        return vac;
    }

    QFileInfo const containerInfo(vac.fileName);
    if (!containerInfo.exists())
    {
        return vac;
    }

    // Compute the name of the cache file. The modification date of the
    // collection file is encoded in the file name, so the cache entry (and the
    // file URL used by the moving map) changes whenever the collection is
    // updated.
    auto safeName = GeoMaps::VAC::safeFileName(vac.name);
    auto cacheDirName = m_cacheDirectory + u"/"_s + containerInfo.completeBaseName();
    auto cacheFileName = cacheDirName + u"/"_s + safeName + u"-"_s
            + QString::number(containerInfo.lastModified().toSecsSinceEpoch()) + u".webp"_s;

    auto result = vac;
    result.fileName = cacheFileName;
    if (QFile::exists(cacheFileName))
    {
        return result;
    }

    // Extract the raster image from the collection file
    FileFormats::VACCollection collection(vac.fileName);
    if (!collection.isValid())
    {
        return vac;
    }
    auto imageData = collection.imageData(vac.name);
    if (imageData.isEmpty())
    {
        return vac;
    }
    QDir const dir;
    dir.mkpath(cacheDirName);
    if (!FileFormats::DataFileAbstract::saveFileAtomically(cacheFileName, imageData))
    {
        return vac;
    }
    return result;
}

void GeoMaps::VACLibrary::remove(const QString& baseName)
{
    auto vacs = m_vacs;

    QVector<GeoMaps::VAC> vacsToDelete;
    foreach(auto vac, vacs)
    {
        if (vac.name == baseName)
        {
            vacsToDelete.append(vac);
        }
    }

    if (vacsToDelete.isEmpty())
    {
        return;
    }

    foreach (auto vac, vacsToDelete)
    {
        QFile::remove(vac.fileName);
        vacs.removeAll(vac);
    }
    setManualVacs(vacs);
}

QString GeoMaps::VACLibrary::rename(const QString& oldName, const QString& newName)
{
    // Get VAC with old name
    auto vac = get(oldName);
    if (!vac.isValid())
    {
        return tr("VAC <strong>%1</strong> does not exist.").arg(oldName);
    }
    if (!vac.collection.isEmpty())
    {
        return tr("VAC <strong>%1</strong> is part of a chart collection and cannot be renamed.").arg(oldName);
    }

    // Rename raster image file
    auto newFileName = absolutePathForVac(newName);
    if (!QFile::rename(vac.fileName, newFileName))
    {
        return tr("VAC file renaming failed.");
    }

    // Remove old VAC from list, update data and add again
    auto vacs = m_vacs;
    vacs.removeAll(vac);
    vac.fileName = newFileName;
    vac.name = newName;
    vacs.append(vac);
    setManualVacs(vacs);

    return {};
}

QVector<GeoMaps::VAC> GeoMaps::VACLibrary::vacs4Point(const QGeoCoordinate& position)
{
    QVector<GeoMaps::VAC> result;
    const auto constvacs = m_vacs + m_collectionVacs;
    for(const auto& vac : constvacs) {
        if (!vac.isValid())
        {
            continue;
        }
        if (vac.boundingBox().contains(position))
        {
            result.append(vac);
        }
    }
    std::sort(result.begin(), result.end(), [](const GeoMaps::VAC& first, const GeoMaps::VAC& second) {return first.name < second.name; });
    return result;
}



//
// Private Methods
//

void GeoMaps::VACLibrary::janitor()
{
    // Go through the list of all VAC. Find all VACs without image file, and a
    // list of all image file managed by VACs in the list. This all happens on
    // a local copy, which is written back in a single property assignment.
    auto vacs = m_vacs;
    QVector<GeoMaps::VAC> vacsWithoutImageFile;
    QVector<QFileInfo> imageFilesWithVAC;
    for (auto& vac : vacs)
    {
        if (QFile::exists(vac.fileName))
        {
            imageFilesWithVAC.append(QFileInfo(vac.fileName));
        }
        else
        {
            auto newFileName = absolutePathForVac(vac);
            if (QFile::exists(newFileName))
            {
                // This mechanism is necessary after an app update on iOS
                // devices. After an update, the path of the app container is
                // changed, and therefore the location of the vac files => we
                // have to set the path to the current location
                vac.fileName = newFileName;
                imageFilesWithVAC.append(QFileInfo(vac.fileName));
            }
            else
            {
                vacsWithoutImageFile.append(vac);
            }
        }
    }

    // Delete all VACs without image file
    foreach(auto vac, vacsWithoutImageFile)
    {
        vacs.removeAll(vac);
    }
    setManualVacs(vacs);

    // Find list of all image files without VAC
    QVector<QFileInfo> imageFilesWithoutVAC;
    QDirIterator fileIterator(m_vacDirectory, QDir::Files);
    while (fileIterator.hasNext())
    {
        fileIterator.next();
        QFileInfo const fInfo(fileIterator.filePath());
        if (!imageFilesWithVAC.contains(fInfo))
        {
            imageFilesWithoutVAC.append(fInfo);
        }
    }

    // Go through the list of image files without VAC. Try to import them.
    // importVAC() updates m_vacs itself and keeps a file that already sits at
    // its proper place. Files that cannot be imported are moved aside rather
    // than deleted, so that a damaged library index cannot destroy charts.
    foreach(auto fInfo, imageFilesWithoutVAC)
    {
        GeoMaps::VAC const vac(fInfo.filePath(), {});
        auto errorMessage = importVAC(vac);
        if (errorMessage.isEmpty())
        {
            if (fInfo.filePath() != absolutePathForVac(vac))
            {
                QFile::remove(fInfo.filePath());
            }
            continue;
        }
        auto unrecognisedDir = m_vacDirectory + u"/unrecognised"_s;
        QDir().mkpath(unrecognisedDir);
        QFile::rename(fInfo.filePath(), unrecognisedDir + u"/"_s + fInfo.fileName());
    }
}

void GeoMaps::VACLibrary::updateCollections()
{
    // Rebuild m_collectionVacs from the collection files that are currently
    // installed
    QVector<GeoMaps::VAC> collectionVacs;
    QMap<QString, QDateTime> collectionModificationDates;
    const auto files = GlobalObject::dataManager()->vacCollections()->files();
    for (const auto& file : files)
    {
        FileFormats::VACCollection const collection(file);
        if (!collection.isValid())
        {
            qWarning() << "VACLibrary: Ignoring invalid VAC collection file" << file << collection.error();
            continue;
        }
        collectionModificationDates.insert(QFileInfo(file).completeBaseName(), QFileInfo(file).lastModified());
        collectionVacs.append(collection.charts());
    }
    setCollectionVacs(collectionVacs);

    // Clean the extraction cache: remove cache directories for collections
    // that are no longer installed, and cache files whose names do not match
    // the modification date of the current collection file.
    QDirIterator cacheDirIterator(m_cacheDirectory, QDir::Dirs|QDir::NoDotAndDotDot);
    while (cacheDirIterator.hasNext())
    {
        cacheDirIterator.next();
        if (!collectionModificationDates.contains(cacheDirIterator.fileName()))
        {
            QDir(cacheDirIterator.filePath()).removeRecursively();
            continue;
        }
        auto currentSuffix = u"-"_s
                + QString::number(collectionModificationDates.value(cacheDirIterator.fileName()).toSecsSinceEpoch())
                + u".webp"_s;
        QDirIterator cacheFileIterator(cacheDirIterator.filePath(), QDir::Files);
        while (cacheFileIterator.hasNext())
        {
            cacheFileIterator.next();
            if (!cacheFileIterator.fileName().endsWith(currentSuffix))
            {
                QFile::remove(cacheFileIterator.filePath());
            }
        }
    }
}

void GeoMaps::VACLibrary::setManualVacs(const QVector<GeoMaps::VAC>& vacs)
{
    m_vacs = vacs;
    rebuildRows();
}

void GeoMaps::VACLibrary::setCollectionVacs(const QVector<GeoMaps::VAC>& vacs)
{
    m_collectionVacs = vacs;
    rebuildRows();
}

void GeoMaps::VACLibrary::rebuildRows()
{
    auto newRows = m_vacs + m_collectionVacs;
    std::ranges::stable_sort(newRows, &GeoMaps::VACLibrary::lessThan);

    // Both m_rows and newRows are sorted with lessThan(). Merge them and
    // announce every run of vanished or new charts as one row operation, and
    // every chart whose data changed with dataChanged().
    bool changed = false;
    int i = 0;          // Row in m_rows
    qsizetype j = 0;    // Index in newRows
    while ((i < m_rows.size()) || (j < newRows.size()))
    {
        // Run of charts that are no longer in the library
        if ((i < m_rows.size()) && ((j >= newRows.size()) || lessThan(m_rows.at(i), newRows.at(j))))
        {
            int count = 1;
            while ((i + count < m_rows.size()) && ((j >= newRows.size()) || lessThan(m_rows.at(i + count), newRows.at(j))))
            {
                ++count;
            }
            beginRemoveRows({}, i, i + count - 1);
            m_rows.remove(i, count);
            endRemoveRows();
            changed = true;
            continue;
        }

        // Run of charts that are new in the library
        if ((j < newRows.size()) && ((i >= m_rows.size()) || lessThan(newRows.at(j), m_rows.at(i))))
        {
            int count = 1;
            while ((j + count < newRows.size()) && ((i >= m_rows.size()) || lessThan(newRows.at(j + count), m_rows.at(i))))
            {
                ++count;
            }
            beginInsertRows({}, i, i + count - 1);
            for (int k = 0; k < count; ++k)
            {
                m_rows.insert(i + k, newRows.at(j + k));
            }
            endInsertRows();
            i += count;
            j += count;
            changed = true;
            continue;
        }

        // Same chart in both lists. Its data may still have changed, e.g.
        // when the janitor fixes a file name.
        if (m_rows.at(i) != newRows.at(j))
        {
            m_rows[i] = newRows.at(j);
            auto const idx = index(i);
            emit dataChanged(idx, idx);
            changed = true;
        }
        ++i;
        ++j;
    }

    m_isEmpty = m_rows.isEmpty();
    m_hasManuallyImported = !m_vacs.isEmpty();
    if (changed)
    {
        emit vacsChanged();
    }
}

bool GeoMaps::VACLibrary::lessThan(const GeoMaps::VAC& first, const GeoMaps::VAC& second)
{
    auto const bySection = QString::compare(first.section(), second.section());
    if (bySection != 0)
    {
        return bySection < 0;
    }
    auto const byName = QString::compare(first.name, second.name);
    if (byName != 0)
    {
        return byName < 0;
    }
    return QString::compare(first.fileName, second.fileName) < 0;
}

void GeoMaps::VACLibrary::save()
{
    // Serialise first, then write atomically. A write that was interrupted
    // half-way used to leave an empty VAC.data behind, after which the janitor
    // treated every chart file as orphaned.
    QByteArray data;
    {
        QDataStream dataStream(&data, QIODeviceBase::WriteOnly);
        dataStream << m_vacs;
    }
    (void)FileFormats::DataFileAbstract::saveFileAtomically(m_dataFileName, data);
}

QString GeoMaps::VACLibrary::absolutePathForVac(const GeoMaps::VAC& vac)
{
    return absolutePathForVac(vac.name);
}

QString GeoMaps::VACLibrary::absolutePathForVac(const QString& name)
{
    // Names come from user files; never let them escape the VAC directory.
    return m_vacDirectory + "/" + GeoMaps::VAC::safeFileName(name) + ".webp";
}
