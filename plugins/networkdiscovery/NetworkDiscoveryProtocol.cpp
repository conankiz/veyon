// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QRandomGenerator>

#include "NetworkDiscoveryProtocol.h"

namespace NetworkDiscoveryProtocol
{

static const QByteArray Magic = QByteArrayLiteral("VEYON-DISCOVERY");

// used when no shared secret is configured: datagrams are then only protected against corruption
static const QByteArray DefaultKey = QByteArrayLiteral("veyon-network-discovery");

static QByteArray effectiveKey(const QByteArray& secret)
{
	return secret.isEmpty() ? DefaultKey : secret;
}



static QByteArray sign(const QByteArray& payload, const QByteArray& secret)
{
	return QMessageAuthenticationCode::hash(payload, effectiveKey(secret), QCryptographicHash::Sha256);
}



static bool constantTimeEquals(const QByteArray& a, const QByteArray& b)
{
	if (a.size() != b.size())
	{
		return false;
	}

	char diff = 0;
	for (int i = 0; i < a.size(); ++i)
	{
		diff |= static_cast<char>(a.at(i) ^ b.at(i));
	}

	return diff == 0;
}



static QByteArray encode(const QJsonObject& json, const QByteArray& secret)
{
	const auto payload = QJsonDocument(json).toJson(QJsonDocument::Compact);
	return Magic + '\n' + sign(payload, secret).toBase64() + '\n' + payload;
}



static QString boundedString(const QJsonValue& value)
{
	return value.toString().left(MaximumFieldLength);
}



QByteArray createNonce()
{
	QByteArray nonce(NonceSize, Qt::Uninitialized);
	for (int i = 0; i < nonce.size(); ++i)
	{
		nonce[i] = static_cast<char>(QRandomGenerator::system()->bounded(256));
	}
	return nonce;
}



QByteArray encodeQuery(const QByteArray& nonce, const QByteArray& secret)
{
	return encode(QJsonObject{
					  {QStringLiteral("v"), ProtocolVersion},
					  {QStringLiteral("type"), QStringLiteral("query")},
					  {QStringLiteral("nonce"), QString::fromLatin1(nonce.toBase64())}
				  }, secret);
}



QByteArray encodeAnnouncement(const QByteArray& nonce, const Announcement& announcement, const QByteArray& secret)
{
	QJsonArray interfaces;
	for (const auto& interfaceInfo : announcement.interfaces.mid(0, MaximumInterfaceCount))
	{
		interfaces.append(QJsonObject{
							  {QStringLiteral("addr"), interfaceInfo.address},
							  {QStringLiteral("prefix"), interfaceInfo.prefixLength},
							  {QStringLiteral("mac"), interfaceInfo.macAddress}
						  });
	}

	return encode(QJsonObject{
					  {QStringLiteral("v"), ProtocolVersion},
					  {QStringLiteral("type"), QStringLiteral("announce")},
					  {QStringLiteral("nonce"), QString::fromLatin1(nonce.toBase64())},
					  {QStringLiteral("host"), announcement.hostName},
					  {QStringLiteral("location"), announcement.location},
					  {QStringLiteral("port"), announcement.serverPort},
					  {QStringLiteral("version"), announcement.veyonVersion},
					  {QStringLiteral("interfaces"), interfaces}
				  }, secret);
}



Message decode(const QByteArray& datagram, const QByteArray& secret)
{
	if (datagram.size() > MaximumDatagramSize)
	{
		return {};
	}

	const auto firstSeparator = datagram.indexOf('\n');
	if (firstSeparator < 0 || datagram.left(firstSeparator) != Magic)
	{
		return {};
	}

	const auto secondSeparator = datagram.indexOf('\n', firstSeparator + 1);
	if (secondSeparator < 0)
	{
		return {};
	}

	const auto signature = QByteArray::fromBase64(datagram.mid(firstSeparator + 1, secondSeparator - firstSeparator - 1));
	const auto payload = datagram.mid(secondSeparator + 1);

	if (constantTimeEquals(signature, sign(payload, secret)) == false)
	{
		return {};
	}

	QJsonParseError parseError{};
	const auto document = QJsonDocument::fromJson(payload, &parseError);
	if (parseError.error != QJsonParseError::NoError || document.isObject() == false)
	{
		return {};
	}

	const auto json = document.object();
	if (json.value(QStringLiteral("v")).toInt() != ProtocolVersion)
	{
		return {};
	}

	Message message;
	message.nonce = QByteArray::fromBase64(json.value(QStringLiteral("nonce")).toString().toLatin1());
	if (message.nonce.size() != NonceSize)
	{
		return {};
	}

	const auto type = json.value(QStringLiteral("type")).toString();
	if (type == QLatin1String("query"))
	{
		message.type = MessageType::Query;
		return message;
	}

	if (type != QLatin1String("announce"))
	{
		return {};
	}

	auto& announcement = message.announcement;
	announcement.hostName = boundedString(json.value(QStringLiteral("host"))).trimmed();
	announcement.location = boundedString(json.value(QStringLiteral("location"))).trimmed();
	announcement.serverPort = json.value(QStringLiteral("port")).toInt();
	announcement.veyonVersion = boundedString(json.value(QStringLiteral("version")));

	if (announcement.hostName.isEmpty() || announcement.serverPort <= 0 || announcement.serverPort > 65535)
	{
		return {};
	}

	const auto interfaces = json.value(QStringLiteral("interfaces")).toArray();
	for (const auto& interfaceValue : interfaces)
	{
		if (announcement.interfaces.size() >= MaximumInterfaceCount)
		{
			break;
		}
		const auto interfaceObject = interfaceValue.toObject();
		announcement.interfaces.append({
			boundedString(interfaceObject.value(QStringLiteral("addr"))),
			interfaceObject.value(QStringLiteral("prefix")).toInt(-1),
			boundedString(interfaceObject.value(QStringLiteral("mac")))
		});
	}

	message.type = MessageType::Announcement;
	return message;
}



InterfaceInfo matchingInterface(const Announcement& announcement, const QString& peerAddress)
{
	for (const auto& interfaceInfo : announcement.interfaces)
	{
		if (interfaceInfo.address == peerAddress)
		{
			return interfaceInfo;
		}
	}

	return announcement.interfaces.isEmpty() ? InterfaceInfo{} : announcement.interfaces.constFirst();
}



QString subnetName(const QString& address, int prefixLength)
{
	if (prefixLength < 0 || prefixLength > 32)
	{
		return {};
	}

	const auto parts = address.split(QLatin1Char('.'));
	if (parts.size() != 4)
	{
		return {};
	}

	quint32 ipv4 = 0;
	for (const auto& part : parts)
	{
		bool ok = false;
		const auto value = part.toUInt(&ok);
		if (ok == false || value > 255)
		{
			return {};
		}
		ipv4 = (ipv4 << 8) | value;
	}

	const quint32 mask = prefixLength == 0 ? 0 : (0xffffffffU << (32 - prefixLength));
	const auto network = ipv4 & mask;

	return QStringLiteral("%1.%2.%3.%4/%5")
		.arg((network >> 24) & 0xff)
		.arg((network >> 16) & 0xff)
		.arg((network >> 8) & 0xff)
		.arg(network & 0xff)
		.arg(prefixLength);
}

}
