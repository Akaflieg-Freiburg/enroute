/***************************************************************************
 *   Copyright (C) 2021-2026 by Stefan Kebekus                             *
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

#include "traffic/TrafficDataSource_Tcp.h"

using namespace Qt::Literals::StringLiterals;

// Maximum length of a single line read from the network stream. A longer line is
// split across reads rather than buffered whole, which bounds memory use should a
// peer stream data without a newline. Legitimate FLARM/NMEA lines are far shorter.
constexpr qint64 maxLineLength = 1024;


Traffic::TrafficDataSource_Tcp::TrafficDataSource_Tcp(bool isCanonical, QString hostName, quint16 port, QObject *parent) :
    Traffic::TrafficDataSource_AbstractSocket(isCanonical, parent),
    m_hostName(std::move(hostName)), m_port(port)
{
    // Connection Info
    m_connectionInfo = Traffic::ConnectionInfo(m_hostName, m_port, canonical());

    // Connect socket
    connect(&m_socket, &QTcpSocket::errorOccurred, this, &Traffic::TrafficDataSource_Tcp::onErrorOccurred);
    connect(&m_socket, &QTcpSocket::readyRead, this, &Traffic::TrafficDataSource_Tcp::onReadyRead);
    connect(&m_socket, &QTcpSocket::stateChanged, this, &Traffic::TrafficDataSource_Tcp::onStateChanged);
    connect(&m_socket, &QAbstractSocket::disconnected, this, [this]() {
        // Auto-reconnect only while a connection is still wanted.
        if (m_connectionDesired)
        {
            connectToTrafficReceiver();
        }
    }, Qt::ConnectionType::QueuedConnection);

    // Socket options only take effect once the underlying socket exists, which
    // is guaranteed after "connected" has been emitted.
    connect(&m_socket, &QAbstractSocket::connected, this, [this]() {
        m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_socket.setSocketOption(QAbstractSocket::KeepAliveOption, 1);
    });

    // Set up text stream
    m_textStream.setDevice(&m_socket);
    m_textStream.setEncoding(QStringConverter::Latin1);

    //
    // Initialize properties
    //
    onStateChanged(m_socket.state());
}

Traffic::TrafficDataSource_Tcp::~TrafficDataSource_Tcp()
{

    Traffic::TrafficDataSource_Tcp::disconnectFromTrafficReceiver();
    setReceivingHeartbeat(false); // This will release the WiFi lock if necessary
}

void Traffic::TrafficDataSource_Tcp::connectToTrafficReceiver()
{
    // Do not do anything if the traffic receiver is connected and is receiving.
    if (receivingHeartbeat())
    {
        return;
    }

    // Start new connection
    m_connectionDesired = true;
    m_socket.abort();
    setErrorString();
    m_socket.connectToHost(m_hostName, m_port);
    m_textStream.setDevice(&m_socket);

    // Update properties
    onStateChanged(m_socket.state());
}

void Traffic::TrafficDataSource_Tcp::disconnectFromTrafficReceiver()
{
    // No longer want a connection, so that aborting the socket below does not
    // trigger the automatic reconnect wired to the "disconnected" signal.
    m_connectionDesired = false;

    // Disconnect socket.
    m_socket.abort();

    // Update properties
    onStateChanged(m_socket.state());
}

void Traffic::TrafficDataSource_Tcp::onReadyRead()
{

    QString sentence;
    while( m_textStream.readLineInto(&sentence, maxLineLength) ) {
        emit dataReceived(sentence);

        // Process FLARM sentence. Some devices, such as Stratux, send the line
        // "PASS?" to request a password, but deliver data without one. The
        // parser ignores that line, as it is not a valid NMEA sentence.
        processFLARMData(sentence);
    }

}
