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

#include <QNetworkAccessManager>
#include <QNetworkReply>

#include "dataManagement/SSLErrorHandler.h"

using namespace Qt::Literals::StringLiterals;


DataManagement::SSLErrorHandler::SSLErrorHandler(QObject *parent) :
    GlobalObject(parent)
{
    ;
}


void DataManagement::SSLErrorHandler::deferredInitialization()
{
    QObject::connect(GlobalObject::networkAccessManager(), &QNetworkAccessManager::sslErrors,
                     this, &DataManagement::SSLErrorHandler::onSSLError);
}


void DataManagement::SSLErrorHandler::onSSLError(QNetworkReply* /*reply*/, const QList<QSslError> &errors)
{
    // Never call ignoreSslErrors() here. Without it, the connection is aborted.
    QString result;
    result += "<p>" +
              tr("Enroute is unable to establish a secure internet connection to one or several servers.") +
              "</p>";
    result += u"<ul style='margin-left:-25px;'>"_s;
    foreach(auto error, errors) {
        result += "<li>" + error.errorString() + "</li>";
    }
    result += u"</ul>"_s;
    result += "<p>" +
              tr("Maps, weather data or NOTAMs from these servers cannot be downloaded. Please check the following.") +
              "</p>";
    result += u"<ul style='margin-left:-25px;'>"_s;
    result += "<li>" +
              tr("Are date and time of your device set correctly?") +
              "</li>";
    result += "<li>" +
              tr("Does your Wi-Fi network require you to log in on a web page first?") +
              "</li>";
    result += "<li>" +
              tr("Has your device received system updates recently? Outdated systems lack the security certificates "
                 "that are required for secure connections. "
                 "<a href='https://akaflieg-freiburg.github.io/enrouteManual/forward.html#networksecurity'>See "
                 "the platform notes in the manual</a> for more details.") +
              "</li>";
    result += u"</ul>"_s;
    result += "<p>" +
              tr("If none of this applies, then your internet connection might be manipulated. Try a different network.") +
              "</p>";

    emit sslError(result);
}
