// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QByteArray>
#include <QList>
#include <QString>

// Wire format of the network discovery protocol.
//
// The master broadcasts a query datagram to the discovery port. Every client which receives it
// answers with a unicast announcement to the address and port the query came from. Because the
// announcement is a direct answer to an outgoing datagram, stateful host firewalls on the master
// let it pass without an additional inbound rule.
//
// Datagram layout:  MAGIC '\n' base64(HMAC-SHA256(key, json)) '\n' json
//
// The announcement repeats the nonce of the query it answers, so the master only accepts answers
// to queries it actually sent recently. With a shared secret configured, datagrams with a wrong
// signature are dropped, so unknown hosts can neither answer queries nor make clients answer.
namespace NetworkDiscoveryProtocol
{

static constexpr int ProtocolVersion = 1;
static constexpr int MaximumDatagramSize = 8192;
static constexpr int MaximumInterfaceCount = 32;
static constexpr int MaximumFieldLength = 255;
static constexpr int NonceSize = 16;

enum class MessageType {
	Invalid,
	Query,
	Announcement
};

struct InterfaceInfo
{
	QString address;
	int prefixLength{-1};
	QString macAddress;

	bool operator==(const InterfaceInfo& other) const
	{
		return address == other.address && prefixLength == other.prefixLength && macAddress == other.macAddress;
	}
};

struct Announcement
{
	QString hostName;
	QString location;
	int serverPort{0};
	QString veyonVersion;
	QList<InterfaceInfo> interfaces;
};

struct Message
{
	MessageType type{MessageType::Invalid};
	QByteArray nonce;
	Announcement announcement;
};

QByteArray createNonce();

QByteArray encodeQuery(const QByteArray& nonce, const QByteArray& secret);
QByteArray encodeAnnouncement(const QByteArray& nonce, const Announcement& announcement, const QByteArray& secret);

// returns a message of type Invalid if the datagram is malformed, too large or wrongly signed
Message decode(const QByteArray& datagram, const QByteArray& secret);

// picks the interface whose address equals the address the datagram came from, falls back to the first one
InterfaceInfo matchingInterface(const Announcement& announcement, const QString& peerAddress);

// "192.168.1.0/24" for "192.168.1.37" with prefix 24, empty for invalid input; IPv4 only
QString subnetName(const QString& address, int prefixLength);

}
