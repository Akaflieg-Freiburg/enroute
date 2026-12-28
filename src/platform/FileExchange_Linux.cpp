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

#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeDatabase>
#include <QTemporaryFile>

#include "platform/FileExchange_Linux.h"
#include "fileFormats/DataFileAbstract.h"



Platform::FileExchange::FileExchange(QObject *parent)
    : FileExchange_Abstract(parent)
{
}



//
// Methods
//

void Platform::FileExchange::importContent()
{
    auto fileNameX = QFileDialog::getOpenFileName(nullptr, tr("Import data"), QDir::homePath(), tr("All files (*)"));
    if (!fileNameX.isEmpty())
    {
        processFileOpenRequest(fileNameX, {});
    }
}


QString Platform::FileExchange::shareContent(const QByteArray& content, const QString& mimeType, const QString& fileNameSuffix, const QString& fileNameTemplate)
{
    QMimeDatabase const mimeDataBase;
    // Prefer the explicitly supplied suffix/mime; fall back to content sniffing
    // so that formats like CSV or JSON are not mis-detected as text/plain.
    QString suffix = fileNameSuffix;
    QString mimeComment;
    if (!suffix.isEmpty()) {
        QMimeType const mt = mimeType.isEmpty()
            ? mimeDataBase.mimeTypeForFile(u"x."_s + suffix, QMimeDatabase::MatchExtension)
            : mimeDataBase.mimeTypeForName(mimeType);
        mimeComment = mt.isValid() ? mt.comment() : suffix.toUpper();
    } else {
        QMimeType const mt = mimeDataBase.mimeTypeForData(content);
        suffix = mt.preferredSuffix();
        mimeComment = mt.comment();
    }
    QString selectedFilter;
    auto fileNameX = QFileDialog::getSaveFileName(nullptr,
                                                  tr("Export Data"),
                                                  QDir::homePath() + u"/"_s + fileNameTemplate + u"."_s + suffix,
                                                  tr("%1 (*.%2);;All files (*)").arg(mimeComment, suffix),
                                                  &selectedFilter);
    if (fileNameX.isEmpty())
    {
        return QStringLiteral("abort");
    }

    // Append the suffix if the user left it out, unless the user has chosen
    // "All files". Do not use QFileDialog::setDefaultSuffix() for this. Native
    // dialogs ask before they overwrite a file, but Qt appends the default suffix
    // only later, so that an existing file would be overwritten without warning.
    const QString dotSuffix = u"."_s + suffix;
    const bool allFilesSelected = !selectedFilter.isEmpty() && !selectedFilter.contains(u"*"_s + dotSuffix);
    if (!suffix.isEmpty() && !allFilesSelected && !fileNameX.endsWith(dotSuffix, Qt::CaseInsensitive))
    {
        fileNameX += dotSuffix;
        if (QFileInfo::exists(fileNameX)
            && QMessageBox::question(nullptr,
                                     tr("Export Data"),
                                     tr("The file <strong>%1</strong> already exists. Do you want to replace it?").arg(fileNameX))
                   != QMessageBox::Yes)
        {
            return QStringLiteral("abort");
        }
    }

    // Write atomically, so that a failed write does not leave a truncated
    // file at the user's chosen location.
    QString error;
    if (!FileFormats::DataFileAbstract::saveFileAtomically(fileNameX, content, &error))
    {
        return tr("Unable to write to file <strong>%1</strong>: %2").arg(fileNameX, error);
    }
    return {};
}


QString Platform::FileExchange::viewContent(const QByteArray& content, const QString& /*mimeType*/, const QString& fileNameSuffix, const QString& fileNameTemplate)
{
    QTemporaryFile tmpFile( QDir::tempPath() + u"/"_s + fileNameTemplate+ u".XXXXXX."_s + fileNameSuffix);
    tmpFile.setAutoRemove(false);
    if (!tmpFile.open()) {
        return tr("Unable to open temporary file.");
    }
    tmpFile.write(content);
    tmpFile.close();

    bool const success = QDesktopServices::openUrl(
        QUrl(u"file://"_s + tmpFile.fileName(), QUrl::TolerantMode));
    if (success)
    {
        return {};
    }
    return tr("Unable to open data in other app.");
}
