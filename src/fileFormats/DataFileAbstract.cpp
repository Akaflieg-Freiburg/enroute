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

#include <QDebug>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QUrl>
#if defined(Q_OS_ANDROID)
#include <QCoreApplication>
#include <QJniObject>
#endif

#include "fileFormats/DataFileAbstract.h"

using namespace Qt::Literals::StringLiterals;

#if defined(Q_OS_ANDROID)
Q_DECLARE_JNI_CLASS(ContentFile, "de/akaflieg_freiburg/enroute/ContentFile")
#endif


namespace {

// Opens an Android content URL for reading. QFile must not be used with content
// URLs: Qt decodes and re-encodes the URL. If the file name contains one of the
// characters ()!'*, the new URL differs from the one that the app has permission
// for, and Android denies access. See issue #713.
bool openContentURL(QFile& file, const QString& url)
{
#if defined(Q_OS_ANDROID)
    const auto fileDescriptor = QtJniTypes::ContentFile::callStaticMethod<jint>("openForReading",
                                                                               QNativeInterface::QAndroidApplication::context(),
                                                                               url);
    return (fileDescriptor >= 0) && file.open(fileDescriptor, QIODeviceBase::ReadOnly, QFileDevice::AutoCloseHandle);
#else
    file.setFileName(url);
    return file.open(QIODeviceBase::ReadOnly);
#endif
}

} // namespace


QSharedPointer<QFile> FileFormats::DataFileAbstract::openFileURL(const QString& fileName)
{
    if (fileName.startsWith(u"file://"_s))
    {
        // Desktop file managers hand over percent-encoded URLs, so the path
        // must be decoded rather than obtained by stripping the scheme.
        auto* file = new QFile(QUrl(fileName).toLocalFile());
        return QSharedPointer<QFile>(file);
    }

    if (fileName.startsWith(u"content://"_s))
    {
        auto* file = new QTemporaryFile();
        if (file->open())
        {
            QFile contentFile;
            if (openContentURL(contentFile, fileName))
            {
                auto buffer = contentFile.readAll();
                file->write(buffer);
            }
            else
            {
                qWarning() << "openFileURL: unable to open" << fileName;
            }
            file->close();
        }
        return QSharedPointer<QFile>(file);
    }

    auto *file = new QFile(fileName);
    return QSharedPointer<QFile>(file);
}


bool FileFormats::DataFileAbstract::saveFileAtomically(const QString& path, const QByteArray& data, QString* error, QFileDevice::Permissions permissions)
{
    auto fail = [&path, error](const QString& message) {
        qWarning() << "saveFileAtomically:" << path << message;
        if (error != nullptr)
        {
            *error = message;
        }
        return false;
    };

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return fail(file.errorString());
    }
    if (file.write(data) != data.size())
    {
        auto message = file.errorString();
        file.cancelWriting();
        return fail(message);
    }
    if ((permissions != QFileDevice::Permissions{}) && !file.setPermissions(permissions))
    {
        auto message = file.errorString();
        file.cancelWriting();
        return fail(message);
    }
    if (!file.commit())
    {
        return fail(file.errorString());
    }
    return true;
}
