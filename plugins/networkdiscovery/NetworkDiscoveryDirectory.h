// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDateTime>
#include <QHash>
#include <QHostAddress>

#include "NetworkObjectDirectory.h"

class QTimer;
class QUdpSocket;
class NetworkDiscoveryConfiguration;

// Network object directory for the Veyon Master which finds client computers on its own by
// broadcasting discovery queries. Computers are grouped by the location configured on the client
// or, if none is set, by the client's IPv4 subnet. IP addresses are refreshed with every answer,
// so computers with addresses assigned by DHCP keep working without manual configuration.
class NetworkDiscoveryDirectory : public NetworkObjectDirectory
{
	Q_OBJECT
public:
	NetworkDiscoveryDirectory(NetworkDiscoveryConfiguration& configuration, QObject* parent);

	void update() override;

private:
	static constexpr int MinimumQueryInterval = 2;
	static constexpr int RecentNonceCount = 6;
	static constexpr int MaximumDiscoveredComputers = 4096;

	struct DiscoveredComputer
	{
		QString name;
		QString hostAddress;
		QString macAddress;
		QString location;
		QDateTime lastSeen;
	};

	void sendQuery();
	void readPendingDatagrams();
	void synchronizeObjects();
	QList<QHostAddress> broadcastAddresses() const;

	QString defaultLocationName() const;

	NetworkDiscoveryConfiguration& m_configuration;
	QUdpSocket* m_socket;
	QTimer* m_queryTimer;
	QByteArray m_secret;
	QList<QByteArray> m_recentNonces;
	QHash<QString, DiscoveredComputer> m_discoveredComputers;
};
