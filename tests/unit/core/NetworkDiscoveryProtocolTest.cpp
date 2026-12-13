// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QtTest>

#include "NetworkDiscoveryProtocol.h"

using namespace NetworkDiscoveryProtocol;

class NetworkDiscoveryProtocolTest : public QObject
{
	Q_OBJECT
private:
	static Announcement sampleAnnouncement()
	{
		Announcement announcement;
		announcement.hostName = QStringLiteral("PC-01");
		announcement.location = QStringLiteral("Phòng máy 1");
		announcement.serverPort = 11100;
		announcement.veyonVersion = QStringLiteral("4.11.7");
		announcement.interfaces = {
			{QStringLiteral("10.0.0.5"), 8, QStringLiteral("AA:BB:CC:00:00:01")},
			{QStringLiteral("192.168.1.37"), 24, QStringLiteral("AA:BB:CC:00:00:02")}
		};
		return announcement;
	}

private Q_SLOTS:
	void queryRoundTrip()
	{
		const auto nonce = createNonce();
		QCOMPARE(nonce.size(), NonceSize);

		const auto message = decode(encodeQuery(nonce, "secret"), "secret");
		QCOMPARE(message.type, MessageType::Query);
		QCOMPARE(message.nonce, nonce);
	}

	void announcementRoundTrip()
	{
		const auto nonce = createNonce();
		const auto announcement = sampleAnnouncement();

		const auto message = decode(encodeAnnouncement(nonce, announcement, "secret"), "secret");
		QCOMPARE(message.type, MessageType::Announcement);
		QCOMPARE(message.nonce, nonce);
		QCOMPARE(message.announcement.hostName, announcement.hostName);
		QCOMPARE(message.announcement.location, announcement.location);
		QCOMPARE(message.announcement.serverPort, announcement.serverPort);
		QCOMPARE(message.announcement.veyonVersion, announcement.veyonVersion);
		QCOMPARE(message.announcement.interfaces, announcement.interfaces);
	}

	void emptySecretStillWorks()
	{
		const auto nonce = createNonce();
		QCOMPARE(decode(encodeQuery(nonce, {}), {}).type, MessageType::Query);
	}

	void wrongSecretIsRejected()
	{
		const auto nonce = createNonce();
		QCOMPARE(decode(encodeQuery(nonce, "secret"), "other").type, MessageType::Invalid);
		QCOMPARE(decode(encodeQuery(nonce, "secret"), {}).type, MessageType::Invalid);
		QCOMPARE(decode(encodeAnnouncement(nonce, sampleAnnouncement(), {}), "secret").type, MessageType::Invalid);
	}

	void tamperedPayloadIsRejected()
	{
		auto datagram = encodeAnnouncement(createNonce(), sampleAnnouncement(), "secret");
		datagram.replace("PC-01", "PC-02");
		QCOMPARE(decode(datagram, "secret").type, MessageType::Invalid);
	}

	void malformedDatagramsAreRejected()
	{
		QCOMPARE(decode({}, {}).type, MessageType::Invalid);
		QCOMPARE(decode("garbage", {}).type, MessageType::Invalid);
		QCOMPARE(decode("VEYON-DISCOVERY\n", {}).type, MessageType::Invalid);
		QCOMPARE(decode("VEYON-DISCOVERY\nAAAA\n{}", {}).type, MessageType::Invalid);
		QCOMPARE(decode(QByteArray(MaximumDatagramSize + 1, 'x'), {}).type, MessageType::Invalid);

		auto datagram = encodeQuery(createNonce(), {});
		datagram.replace("VEYON-DISCOVERY", "OTHER-PROTOCOL");
		QCOMPARE(decode(datagram, {}).type, MessageType::Invalid);
	}

	void invalidAnnouncementsAreRejected()
	{
		auto announcement = sampleAnnouncement();
		announcement.hostName.clear();
		QCOMPARE(decode(encodeAnnouncement(createNonce(), announcement, {}), {}).type, MessageType::Invalid);

		announcement = sampleAnnouncement();
		announcement.serverPort = 70000;
		QCOMPARE(decode(encodeAnnouncement(createNonce(), announcement, {}), {}).type, MessageType::Invalid);

		QCOMPARE(decode(encodeQuery("short", {}), {}).type, MessageType::Invalid);
	}

	void fieldsAreBounded()
	{
		auto announcement = sampleAnnouncement();
		announcement.hostName = QString(1000, QLatin1Char('h'));
		for (int i = 0; i < 100; ++i)
		{
			announcement.interfaces.append({QStringLiteral("10.0.0.%1").arg(i), 24, {}});
		}

		const auto message = decode(encodeAnnouncement(createNonce(), announcement, {}), {});
		QCOMPARE(message.type, MessageType::Announcement);
		QCOMPARE(message.announcement.hostName.size(), MaximumFieldLength);
		QVERIFY(message.announcement.interfaces.size() <= MaximumInterfaceCount);
	}

	void matchingInterfaceIsFound()
	{
		const auto announcement = sampleAnnouncement();
		QCOMPARE(matchingInterface(announcement, QStringLiteral("192.168.1.37")).macAddress, QStringLiteral("AA:BB:CC:00:00:02"));
		QCOMPARE(matchingInterface(announcement, QStringLiteral("172.16.0.1")).macAddress, QStringLiteral("AA:BB:CC:00:00:01"));
		QVERIFY(matchingInterface({}, QStringLiteral("172.16.0.1")).address.isEmpty());
	}

	void subnetNames()
	{
		QCOMPARE(subnetName(QStringLiteral("192.168.1.37"), 24), QStringLiteral("192.168.1.0/24"));
		QCOMPARE(subnetName(QStringLiteral("10.20.30.40"), 16), QStringLiteral("10.20.0.0/16"));
		QCOMPARE(subnetName(QStringLiteral("10.20.30.40"), 32), QStringLiteral("10.20.30.40/32"));
		QCOMPARE(subnetName(QStringLiteral("10.20.30.40"), 0), QStringLiteral("0.0.0.0/0"));
		QVERIFY(subnetName(QStringLiteral("10.20.30.40"), 33).isEmpty());
		QVERIFY(subnetName(QStringLiteral("10.20.30"), 24).isEmpty());
		QVERIFY(subnetName(QStringLiteral("10.20.30.400"), 24).isEmpty());
		QVERIFY(subnetName(QStringLiteral("fe80::1"), 64).isEmpty());
	}
};

QTEST_APPLESS_MAIN(NetworkDiscoveryProtocolTest)
#include "NetworkDiscoveryProtocolTest.moc"
