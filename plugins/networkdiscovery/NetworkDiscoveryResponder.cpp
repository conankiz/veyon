// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QHostInfo>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QUdpSocket>

#include "NetworkDiscoveryConfiguration.h"
#include "NetworkDiscoveryResponder.h"
#include "VeyonConfiguration.h"
#include "VeyonCore.h"


NetworkDiscoveryResponder::NetworkDiscoveryResponder(NetworkDiscoveryConfiguration& configuration, QObject* parent) :
	QObject(parent),
	m_configuration(configuration),
	m_socket(new QUdpSocket(this))
{
	connect(m_socket, &QUdpSocket::readyRead, this, &NetworkDiscoveryResponder::readPendingDatagrams);
}



bool NetworkDiscoveryResponder::start()
{
	m_secret = m_configuration.sharedSecret().plainText().toByteArray();

	const auto port = static_cast<quint16>(m_configuration.port());

	// several Veyon Server instances (multi-session mode) share the port and all answer
	if (m_socket->bind(QHostAddress(QHostAddress::AnyIPv4), port,
					   QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint) == false)
	{
		vWarning() << "could not bind UDP port" << port << m_socket->errorString();
		return false;
	}

	vDebug() << "listening for discovery queries on UDP port" << port;

	return true;
}



void NetworkDiscoveryResponder::readPendingDatagrams()
{
	while (m_socket->hasPendingDatagrams())
	{
		const auto datagram = m_socket->receiveDatagram(NetworkDiscoveryProtocol::MaximumDatagramSize + 1);
		if (datagram.isValid() == false)
		{
			continue;
		}

		const auto message = NetworkDiscoveryProtocol::decode(datagram.data(), m_secret);
		if (message.type != NetworkDiscoveryProtocol::MessageType::Query)
		{
			continue;
		}

		const auto peer = datagram.senderAddress().toString();
		if (isRateLimited(peer))
		{
			continue;
		}

		const auto reply = NetworkDiscoveryProtocol::encodeAnnouncement(message.nonce, currentAnnouncement(), m_secret);
		m_socket->writeDatagram(reply, datagram.senderAddress(), datagram.senderPort());
	}
}



bool NetworkDiscoveryResponder::isRateLimited(const QString& peer)
{
	if (m_lastReplies.size() > MaximumTrackedPeers)
	{
		m_lastReplies.clear();
	}

	auto& timer = m_lastReplies[peer];
	if (timer.isValid() && timer.elapsed() < MinimumReplyInterval)
	{
		return true;
	}

	timer.start();
	return false;
}



NetworkDiscoveryProtocol::Announcement NetworkDiscoveryResponder::currentAnnouncement() const
{
	NetworkDiscoveryProtocol::Announcement announcement;
	announcement.hostName = QHostInfo::localHostName();
	announcement.location = m_configuration.location().trimmed();
	announcement.serverPort = VeyonCore::config().veyonServerPort() + VeyonCore::sessionId();
	announcement.veyonVersion = VeyonCore::versionString();

	const auto interfaces = QNetworkInterface::allInterfaces();
	for (const auto& networkInterface : interfaces)
	{
		const auto flags = networkInterface.flags();
		if (flags.testFlag(QNetworkInterface::IsUp) == false ||
			flags.testFlag(QNetworkInterface::IsRunning) == false ||
			flags.testFlag(QNetworkInterface::IsLoopBack))
		{
			continue;
		}

		for (const auto& entry : networkInterface.addressEntries())
		{
			if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol)
			{
				announcement.interfaces.append({entry.ip().toString(), entry.prefixLength(),
												networkInterface.hardwareAddress()});
			}
		}
	}

	return announcement;
}
