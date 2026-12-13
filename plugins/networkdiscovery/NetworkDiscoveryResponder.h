// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QObject>

#include "NetworkDiscoveryProtocol.h"

class QUdpSocket;
class NetworkDiscoveryConfiguration;

// Runs inside the Veyon Server on each client computer and answers discovery queries of masters.
class NetworkDiscoveryResponder : public QObject
{
	Q_OBJECT
public:
	explicit NetworkDiscoveryResponder(NetworkDiscoveryConfiguration& configuration, QObject* parent = nullptr);

	bool start();

private:
	static constexpr int MinimumReplyInterval = 500; // ms per peer
	static constexpr int MaximumTrackedPeers = 1024;

	void readPendingDatagrams();
	bool isRateLimited(const QString& peer);

	NetworkDiscoveryProtocol::Announcement currentAnnouncement() const;

	NetworkDiscoveryConfiguration& m_configuration;
	QUdpSocket* m_socket{nullptr};
	QByteArray m_secret;
	QHash<QString, QElapsedTimer> m_lastReplies;
};
