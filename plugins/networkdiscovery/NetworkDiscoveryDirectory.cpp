// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <algorithm>

#include <QJsonObject>
#include <QMap>
#include <QNetworkDatagram>
#include <QNetworkInterface>
#include <QRegularExpression>
#include <QTimer>
#include <QUdpSocket>

#include "NetworkDiscoveryConfiguration.h"
#include "NetworkDiscoveryDirectory.h"
#include "NetworkDiscoveryProtocol.h"
#include "VeyonConfiguration.h"

// namespace for deterministic UIDs of discovered objects, so they stay the same across restarts
static const QUuid DiscoveryUidNamespace{QStringLiteral("{3f7a1c52-9b0e-4d8f-a6c1-2e5b7d904c18}")};


NetworkDiscoveryDirectory::NetworkDiscoveryDirectory(NetworkDiscoveryConfiguration& configuration, QObject* parent) :
	NetworkObjectDirectory(parent),
	m_configuration(configuration),
	m_socket(new QUdpSocket(this)),
	m_queryTimer(new QTimer(this))
{
	m_secret = m_configuration.sharedSecret().plainText().toByteArray();

	// an ephemeral port: answers to our own broadcasts pass stateful host firewalls
	if (m_socket->bind(QHostAddress(QHostAddress::AnyIPv4), 0) == false)
	{
		vWarning() << "could not bind UDP socket:" << m_socket->errorString();
	}

	connect(m_socket, &QUdpSocket::readyRead, this, &NetworkDiscoveryDirectory::readPendingDatagrams);

	connect(m_queryTimer, &QTimer::timeout, this, &NetworkDiscoveryDirectory::sendQuery);
	m_queryTimer->start(qMax<int>(MinimumQueryInterval, m_configuration.queryInterval()) * 1000);

	QTimer::singleShot(0, this, &NetworkDiscoveryDirectory::sendQuery);
}



void NetworkDiscoveryDirectory::update()
{
	synchronizeObjects();
	sendQuery();
}



void NetworkDiscoveryDirectory::sendQuery()
{
	const auto nonce = NetworkDiscoveryProtocol::createNonce();

	m_recentNonces.append(nonce);
	while (m_recentNonces.size() > RecentNonceCount)
	{
		m_recentNonces.removeFirst();
	}

	const auto datagram = NetworkDiscoveryProtocol::encodeQuery(nonce, m_secret);
	const auto port = static_cast<quint16>(m_configuration.port());

	for (const auto& address : broadcastAddresses())
	{
		m_socket->writeDatagram(datagram, address, port);
	}

	// expire computers which have not answered for too long
	synchronizeObjects();
}



QList<QHostAddress> NetworkDiscoveryDirectory::broadcastAddresses() const
{
	QList<QHostAddress> addresses{QHostAddress::Broadcast};

	const auto interfaces = QNetworkInterface::allInterfaces();
	for (const auto& networkInterface : interfaces)
	{
		const auto flags = networkInterface.flags();
		if (flags.testFlag(QNetworkInterface::IsUp) == false ||
			flags.testFlag(QNetworkInterface::IsLoopBack) ||
			flags.testFlag(QNetworkInterface::CanBroadcast) == false)
		{
			continue;
		}

		for (const auto& entry : networkInterface.addressEntries())
		{
			if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol &&
				entry.broadcast().isNull() == false &&
				addresses.contains(entry.broadcast()) == false)
			{
				addresses.append(entry.broadcast());
			}
		}
	}

	// directed broadcasts or single addresses for subnets behind routers
	const auto additionalAddresses = m_configuration.additionalBroadcastAddresses()
										 .split(QRegularExpression(QStringLiteral("[\\s,;]+")), Qt::SkipEmptyParts);
	for (const auto& additionalAddress : additionalAddresses)
	{
		const QHostAddress address(additionalAddress);
		if (address.protocol() == QAbstractSocket::IPv4Protocol && addresses.contains(address) == false)
		{
			addresses.append(address);
		}
		else if (address.isNull())
		{
			vWarning() << "ignoring invalid broadcast address" << additionalAddress;
		}
	}

	return addresses;
}



void NetworkDiscoveryDirectory::readPendingDatagrams()
{
	bool changed = false;

	while (m_socket->hasPendingDatagrams())
	{
		const auto datagram = m_socket->receiveDatagram(NetworkDiscoveryProtocol::MaximumDatagramSize + 1);
		if (datagram.isValid() == false)
		{
			continue;
		}

		const auto message = NetworkDiscoveryProtocol::decode(datagram.data(), m_secret);
		if (message.type != NetworkDiscoveryProtocol::MessageType::Announcement ||
			m_recentNonces.contains(message.nonce) == false)
		{
			continue;
		}

		bool isIPv4 = false;
		const auto ipv4 = datagram.senderAddress().toIPv4Address(&isIPv4);
		if (isIPv4 == false)
		{
			continue;
		}

		const auto peerAddress = QHostAddress(ipv4).toString();
		const auto& announcement = message.announcement;
		const auto interfaceInfo = NetworkDiscoveryProtocol::matchingInterface(announcement, peerAddress);

		const auto defaultPort = VeyonCore::config().veyonServerPort();
		const auto hasDefaultPort = announcement.serverPort == defaultPort;

		DiscoveredComputer computer;
		computer.name = hasDefaultPort ? announcement.hostName
									   : QStringLiteral("%1 (%2)").arg(announcement.hostName).arg(announcement.serverPort - defaultPort);
		computer.hostAddress = hasDefaultPort ? peerAddress
											  : QStringLiteral("%1:%2").arg(peerAddress).arg(announcement.serverPort);
		computer.macAddress = interfaceInfo.macAddress;
		computer.location = announcement.location;
		if (computer.location.isEmpty())
		{
			computer.location = NetworkDiscoveryProtocol::subnetName(peerAddress, interfaceInfo.address == peerAddress
																				  ? interfaceInfo.prefixLength : 24);
		}
		if (computer.location.isEmpty())
		{
			computer.location = defaultLocationName();
		}
		computer.lastSeen = QDateTime::currentDateTimeUtc();

		const auto key = QStringLiteral("%1:%2").arg(announcement.hostName.toLower()).arg(announcement.serverPort);

		auto it = m_discoveredComputers.find(key);
		if (it == m_discoveredComputers.end())
		{
			if (m_discoveredComputers.size() >= MaximumDiscoveredComputers)
			{
				continue;
			}
			vDebug() << "discovered" << computer.name << "at" << computer.hostAddress << "in" << computer.location;
			m_discoveredComputers.insert(key, computer);
			changed = true;
		}
		else
		{
			changed |= it->name != computer.name ||
					   it->hostAddress != computer.hostAddress ||
					   it->macAddress != computer.macAddress ||
					   it->location != computer.location;
			*it = computer;
		}
	}

	if (changed)
	{
		synchronizeObjects();
	}
}



void NetworkDiscoveryDirectory::synchronizeObjects()
{
	const auto offlineTimeout = m_configuration.offlineTimeout();
	if (offlineTimeout > 0)
	{
		const auto now = QDateTime::currentDateTimeUtc();
		for (auto it = m_discoveredComputers.begin(); it != m_discoveredComputers.end(); )
		{
			if (it->lastSeen.secsTo(now) > offlineTimeout)
			{
				vDebug() << "removing" << it->name << "which has not answered for" << offlineTimeout << "seconds";
				it = m_discoveredComputers.erase(it);
			}
			else
			{
				++it;
			}
		}
	}

	struct LocationEntry
	{
		NetworkObject location;
		NetworkObjectList computers;
	};

	// sorted by lower-case location name
	QMap<QString, LocationEntry> locations;

	if (m_configuration.includeBuiltinDirectory())
	{
		// not reloaded from the store here, as that would also discard unsaved settings of the running master
		NetworkDiscoveryBuiltinDirectoryConfiguration builtinConfiguration(&VeyonCore::config());
		const auto builtinObjects = builtinConfiguration.networkObjects();

		QHash<NetworkObject::Uid, QString> locationKeys;
		for (const auto& value : builtinObjects)
		{
			const NetworkObject object(value.toObject());
			if (object.type() == NetworkObject::Type::Location)
			{
				const auto locationKey = object.name().toLower();
				locationKeys[object.uid()] = locationKey;
				locations[locationKey].location = object;
			}
		}

		for (const auto& value : builtinObjects)
		{
			const NetworkObject object(value.toObject());
			if (object.type() == NetworkObject::Type::Host && locationKeys.contains(object.parentUid()))
			{
				locations[locationKeys[object.parentUid()]].computers.append(object);
			}
		}
	}

	for (const auto& computer : std::as_const(m_discoveredComputers))
	{
		const auto locationKey = computer.location.toLower();
		auto& entry = locations[locationKey];
		if (entry.location.isValid() == false)
		{
			entry.location = NetworkObject(NetworkObject::Type::Location, computer.location, {}, {}, {},
										   QUuid::createUuidV5(DiscoveryUidNamespace,
															   QStringLiteral("location:%1").arg(locationKey)));
		}

		// a computer configured manually takes precedence over its discovered counterpart
		const auto alreadyListed = std::any_of(entry.computers.cbegin(), entry.computers.cend(),
											   [&computer](const NetworkObject& object) {
												   return object.name().compare(computer.name, Qt::CaseInsensitive) == 0;
											   });
		if (alreadyListed)
		{
			continue;
		}

		entry.computers.append(NetworkObject(NetworkObject::Type::Host, computer.name,
											 computer.hostAddress, computer.macAddress, {},
											 QUuid::createUuidV5(DiscoveryUidNamespace,
																 QStringLiteral("host:%1:%2").arg(locationKey, computer.name.toLower())),
											 entry.location.uid()));
	}

	NetworkObjectUidList locationUids;
	locationUids.reserve(locations.size());

	for (const auto& entry : std::as_const(locations))
	{
		locationUids.append(entry.location.uid());
		addOrUpdateObject(entry.location, rootObject());

		NetworkObjectUidList computerUids;
		computerUids.reserve(entry.computers.size());

		for (const auto& computer : entry.computers)
		{
			computerUids.append(computer.uid());
			addOrUpdateObject(computer, entry.location);
		}

		removeObjects(entry.location, [&computerUids](const NetworkObject& object) {
			return computerUids.contains(object.uid()) == false;
		});
	}

	removeObjects(rootObject(), [&locationUids](const NetworkObject& object) {
		return locationUids.contains(object.uid()) == false;
	});
}



QString NetworkDiscoveryDirectory::defaultLocationName() const
{
	return tr("Discovered computers");
}
