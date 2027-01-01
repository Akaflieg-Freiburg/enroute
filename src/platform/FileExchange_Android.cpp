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

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QHash>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMimeDatabase>
#include <QStandardPaths>

#include "platform/FileExchange_Android.h"
#include "fileFormats/DataFileAbstract.h"

using namespace Qt::Literals::StringLiterals;

Q_DECLARE_JNI_CLASS(ContentFile, "de/akaflieg_freiburg/enroute/ContentFile")


Platform::FileExchange::FileExchange(QObject *parent)
    : Platform::FileExchange_Abstract(parent)
{
    // Android requires you to use a subdirectory within the AppDataLocation for
    // sending and receiving files. We create this and clear this directory on creation of the Share object -- even if the
    // app didn't exit gracefully, the directory is still cleared when starting
    // the app next time.
    fileExchangeDirectoryName = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/exchange/";
    QDir exchangeDir(fileExchangeDirectoryName);
    exchangeDir.removeRecursively();
    exchangeDir.mkpath(fileExchangeDirectoryName);

}


//
// Methods
//

void Platform::FileExchange::importContent()
{
}


void Platform::FileExchange::onGUISetupCompleted()
{
    // Start receiving file requests. This must not run in the constructor because
    // it has side effects and calls constructors of other GlobalObjects.
    receiveOpenFileRequestsStarted = true;
    QJniObject const activity = QNativeInterface::QAndroidApplication::context();
    if (activity.isValid())
    {
        QJniObject const jniTempDir = QJniObject::fromString(fileExchangeDirectoryName);
        if (!jniTempDir.isValid())
        {
            return;
        }
        activity.callMethod<void>("checkPendingIntents", "(Ljava/lang/String;)V", jniTempDir.object<jstring>());
    }

    if (!pendingReceiveOpenFileRequest.isEmpty())
    {
        processFileOpenRequest(pendingReceiveOpenFileRequest, pendingReceiveOpenFileRequestUnmingledName);
    }
    pendingReceiveOpenFileRequest = {};
}


void Platform::FileExchange::processFileOpenRequest(const QString& path, const QString& unmingledFilename)
{
    if (!receiveOpenFileRequestsStarted)
    {
        pendingReceiveOpenFileRequest = path;
        pendingReceiveOpenFileRequestUnmingledName = unmingledFilename;
        return;
    }
    Platform::FileExchange_Abstract::processFileOpenRequest(path, unmingledFilename);
}


QString Platform::FileExchange::shareContent(const QByteArray& content, const QString& mimeType, const QString& fileNameSuffix, const QString& fileNameTemplate)
{
    QMimeDatabase const db;
    QMimeType const mime = db.mimeTypeForName(mimeType);

    auto tmpPath = contentToTempFile(content, fileNameTemplate + u"."_s + fileNameSuffix);
    bool const success = outgoingIntent(QStringLiteral("sendFile"), tmpPath, mimeType);
    if (success)
    {
        return {};
    }
    return tr("No suitable file sharing app could be found.");
}


QString Platform::FileExchange::viewContent(const QByteArray& content, const QString& mimeType, const QString& fileNameSuffix, const QString& fileNameTemplate)
{
    QString const tmpPath = contentToTempFile(content, fileNameTemplate + u"."_s + fileNameSuffix);
    bool const success = outgoingIntent(QStringLiteral("viewFile"), tmpPath, mimeType);
    if (success)
    {
        return {};
    }
    return tr("No suitable app for viewing this data could be found.");
}


void Platform::FileExchange::saveContent(const QByteArray& content, const QString& mimeType, const QString& fileNameSuffix, const QString& fileNameTemplate)
{
    if (savePending)
    {
        emit saveContentResult(tr("Another file save operation is already in progress."));
        return;
    }

    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (!activity.isValid())
    {
        emit saveContentResult(tr("Unable to open the system file dialog."));
        return;
    }

    QString baseName = fileNameTemplate;
    if (baseName.contains(u"%1"_s))
    {
        QDateTime const now = QDateTime::currentDateTimeUtc();
        baseName = baseName.arg(now.toString(QStringLiteral("yyyy-MM-dd_hh.mm.ss")));
    }

    pendingSaveContent = content;
    pendingSaveSuffix = fileNameSuffix;
    savePending = true;

    // The file name suffix decides the MIME type, not the parameter mimeType.
    // Android's document providers append the extension of the MIME type when
    // the suffix of the suggested name does not map back to that type, so that
    // "track.igc" saved as text/plain became "track.igc.txt". Use the type that
    // Android itself associates with the suffix, or a generic type if Android
    // knows none; for the generic type, the provider keeps the name as given.
    // If the user removes the suffix, onCreateFileResult() appends it again.
    Q_UNUSED(mimeType)
    QString createMimeType = u"application/octet-stream"_s;
    const QJniObject mimeTypeMap = QJniObject::callStaticObjectMethod("android/webkit/MimeTypeMap",
                                                                      "getSingleton",
                                                                      "()Landroid/webkit/MimeTypeMap;");
    if (mimeTypeMap.isValid())
    {
        const QJniObject jSuffix = QJniObject::fromString(fileNameSuffix.toLower());
        const QJniObject androidMimeType = mimeTypeMap.callObjectMethod("getMimeTypeFromExtension",
                                                                        "(Ljava/lang/String;)Ljava/lang/String;",
                                                                        jSuffix.object<jstring>());
        if (androidMimeType.isValid())
        {
            createMimeType = androidMimeType.toString();
        }
    }

    const QJniObject jMimeType = QJniObject::fromString(createMimeType);
    const QJniObject jSuggestedName = QJniObject::fromString(baseName + u"."_s + fileNameSuffix);
    activity.callMethod<void>("createFile", "(Ljava/lang/String;Ljava/lang/String;)V",
                              jMimeType.object<jstring>(), jSuggestedName.object<jstring>());
}


void Platform::FileExchange::onCreateFileResult(const QString& uriString)
{
    if (!savePending)
    {
        // Stale result, e.g. delivered after the app was restarted while the
        // file dialog was open. The content to be saved is gone; ignore.
        return;
    }
    QByteArray const content = pendingSaveContent;
    pendingSaveContent.clear();
    QString const suffix = pendingSaveSuffix;
    pendingSaveSuffix.clear();
    savePending = false;

    if (uriString.isEmpty())
    {
        emit saveContentResult(u"abort"_s);
        return;
    }

    // Do not use QFile here, because it fails if the file name contains
    // parentheses. See the comment in DataFileAbstract.cpp.
    if (!QtJniTypes::ContentFile::callStaticMethod<bool>("write",
                                                         QNativeInterface::QAndroidApplication::context(),
                                                         uriString,
                                                         content))
    {
        emit saveContentResult(tr("Unable to write to file <strong>%1</strong>.").arg(uriString));
        return;
    }

    // The user might have entered a file name without suffix. This must come
    // last, because uriString can become invalid.
    if (!suffix.isEmpty())
    {
        QtJniTypes::ContentFile::callStaticMethod<void>("appendSuffix",
                                                        QNativeInterface::QAndroidApplication::context(),
                                                        uriString,
                                                        suffix);
    }
    emit saveContentResult({});
}


void Platform::FileExchange::openFilePicker(const QString& mime)
{
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (activity.isValid()) {
        const QJniObject mimeTypeStr = QJniObject::fromString(mime);
        activity.callMethod<void>("openFilePicker", "(Ljava/lang/String;)V", mimeTypeStr.object<jstring>());
    }
}


void Platform::FileExchange::openRouteFilePicker()
{
    const QJniObject activity = QNativeInterface::QAndroidApplication::context();
    if (activity.isValid())
    {
        activity.callMethod<void>("openRouteFilePicker", "()V");
    }
}


//
// Private Methods
//

QString Platform::FileExchange::contentToTempFile(const QByteArray& content, const QString& fileNameTemplate)
{
    QDateTime const now = QDateTime::currentDateTimeUtc();
    QString const fname = fileNameTemplate.arg(now.toString(QStringLiteral("yyyy-MM-dd_hh.mm.ss")));

    // in Qt, resources are not stored absolute file paths, so in order to
    // share the content we save it to disk. We save these temporary files
    // when creating new Share objects.
    //
    auto filePath = fileExchangeDirectoryName + fname;

    if (!FileFormats::DataFileAbstract::saveFileAtomically(filePath, content))
    {
        return {};
    }
    return filePath;
}


bool Platform::FileExchange::outgoingIntent(const QString& methodName, const QString& filePath, const QString& mimeType)
{
    QJniObject const jsPath = QJniObject::fromString(filePath);
    QJniObject const jsMimeType = QJniObject::fromString(mimeType);
    auto ok = QJniObject::callStaticMethod<jboolean>("de/akaflieg_freiburg/enroute/MobileAdaptor",
                                                     methodName.toStdString().c_str(),
                                                     "(Ljava/lang/String;Ljava/lang/String;)Z",
                                                     jsPath.object<jstring>(),
                                                     jsMimeType.object<jstring>());
    return ok != 0U;
}


//
// C Methods
//

extern "C" {

// The JNI callbacks below run on the Android UI thread, possibly while main()
// is still constructing the QGuiApplication or has not yet created the global
// objects. They must not touch any GlobalObject themselves; in particular,
// GlobalObject::fileExchange() must not be called here, because that would
// construct the singleton with Android-thread affinity and QML would later
// abort when connecting to it. Convert the Java strings on this thread (the
// JNIEnv is only valid here) and defer everything else to the main thread;
// see GlobalObject::runOnMainThread().
//
// QJniObject::toString() copies the UTF-16 data of the Java string and handles
// null. Avoid GetStringUTFChars(): it returns JNI's modified UTF-8, which is not
// the standard UTF-8 that QString::fromUtf8() expects.

JNIEXPORT void JNICALL Java_de_akaflieg_1freiburg_enroute_MobileAdaptor_setFileReceived(JNIEnv* /*unused*/, jobject /*unused*/, jstring jfname, jstring junmingled)
{
    const QString fname = QJniObject(jfname).toString();
    const QString unmingled = QJniObject(junmingled).toString();
    GlobalObject::runOnMainThread([fname, unmingled]() {
        GlobalObject::fileExchange()->processFileOpenRequest(fname, unmingled);
    });
}

JNIEXPORT void JNICALL Java_de_akaflieg_1freiburg_enroute_MobileAdaptor_setRouteForLibraryReceived(JNIEnv* /*unused*/, jobject /*unused*/, jstring jfname, jstring junmingled)
{
    const QString fname = QJniObject(jfname).toString();
    const QString unmingled = QJniObject(junmingled).toString();
    GlobalObject::runOnMainThread([fname, unmingled]() {
        emit GlobalObject::fileExchange()->importRouteToLibraryRequest(fname, unmingled);
    });
}

JNIEXPORT void JNICALL Java_de_akaflieg_1freiburg_enroute_MobileAdaptor_onCreateFileResult(JNIEnv* /*unused*/, jobject /*unused*/, jstring juri)
{
    const QString uri = QJniObject(juri).toString();
    GlobalObject::runOnMainThread([uri]() {
        GlobalObject::fileExchange()->onCreateFileResult(uri);
    });
}

JNIEXPORT void JNICALL Java_de_akaflieg_1freiburg_enroute_ShareActivity_setFileReceived(JNIEnv* /*unused*/, jobject /*unused*/, jstring jfname, jstring junmingled)
{
    const QString fname = QJniObject(jfname).toString();
    const QString unmingled = QJniObject(junmingled).toString();
    GlobalObject::runOnMainThread([fname, unmingled]() {
        GlobalObject::fileExchange()->processFileOpenRequest(fname, unmingled);
    });
}

JNIEXPORT void JNICALL Java_de_akaflieg_1freiburg_enroute_ShareActivity_setTextReceived(JNIEnv* /*unused*/, jobject /*unused*/, jstring jtext)
{
    const QString text = QJniObject(jtext).toString();
    GlobalObject::runOnMainThread([text]() {
        GlobalObject::fileExchange()->processText(text);
    });
}


}
