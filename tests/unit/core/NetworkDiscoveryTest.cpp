// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QHostInfo>
#include <QSettings>
#include <QTemporaryDir>
#include <QUdpSocket>
#include <QtTest>

#include "Logger.h"
#include "NetworkDiscoveryConfiguration.h"
#include "NetworkDiscoveryDirectory.h"
#include "NetworkDiscoveryResponder.h"
#include "VeyonConfiguration.h"

// end-to-end test: a responder (client side) and a directory (master side) talk over UDP on the loopback interface
class NetworkDiscoveryTest : public QObject
{
	Q_OBJECT
private:
	QTemporaryDir m_configurationDirectory;
	VeyonCore* m_core = nullptr;

	static int freeUdpPort()
	{
		QUdpSocket socket;
		socket.bind(QHostAddress(QHostAddress::LocalHost), 0);
		return socket.localPort();
	}

	static void configure(NetworkDiscoveryConfiguration& configuration, int port, const QString& secret,
						  const QString& location, int offlineTimeout = 300)
	{
		configuration.setPort(port);
		configuration.setSharedSecret(Configuration::Password::fromPlainText(secret.toUtf8()));
		configuration.setLocation(location);
		configuration.setQueryInterval(2);
		configuration.setOfflineTimeout(offlineTimeout);
		// loopback has no broadcast address in containers, so query the responder directly
		configuration.setAdditionalBroadcastAddresses(QStringLiteral("127.0.0.1"));
	}

	static NetworkObjectList locations(const NetworkDiscoveryDirectory& directory)
	{
		return directory.objects(directory.rootObject());
	}

	static NetworkObjectList computers(const NetworkDiscoveryDirectory& directory, const QString& locationName)
	{
		for (const auto& location : locations(directory))
		{
			if (location.name() == locationName)
			{
				return directory.objects(location);
			}
		}
		return {};
	}

private Q_SLOTS:
	void initTestCase()
	{
		QVERIFY(m_configurationDirectory.isValid());
		QSettings::setPath(QSettings::NativeFormat, QSettings::SystemScope, m_configurationDirectory.filePath(QStringLiteral("system")));
		QSettings::setPath(QSettings::NativeFormat, QSettings::UserScope, m_configurationDirectory.filePath(QStringLiteral("user")));

		m_core = new VeyonCore(QCoreApplication::instance(), VeyonCore::Component::CLI, QStringLiteral("NetworkDiscoveryTest"));
	}

	void cleanupTestCase()
	{
		delete m_core;
	}

	void discoversComputerWithLocation()
	{
		NetworkDiscoveryConfiguration configuration(&VeyonCore::config());
		configure(configuration, freeUdpPort(), QStringLiteral("classroom-secret"), QStringLiteral("Room 1"));

		NetworkDiscoveryResponder responder(configuration);
		QVERIFY(responder.start());

		NetworkDiscoveryDirectory directory(configuration, nullptr);

		QTRY_COMPARE_WITH_TIMEOUT(computers(directory, QStringLiteral("Room 1")).size(), 1, 5000);

		const auto computer = computers(directory, QStringLiteral("Room 1")).constFirst();
		QCOMPARE(computer.type(), NetworkObject::Type::Host);
		QCOMPARE(computer.name(), QHostInfo::localHostName());
		QCOMPARE(computer.hostAddress(), QStringLiteral("127.0.0.1"));
		QCOMPARE(locations(directory).size(), 1);
	}

	void groupsBySubnetWithoutLocation()
	{
		NetworkDiscoveryConfiguration configuration(&VeyonCore::config());
		configure(configuration, freeUdpPort(), {}, {});

		NetworkDiscoveryResponder responder(configuration);
		QVERIFY(responder.start());

		NetworkDiscoveryDirectory directory(configuration, nullptr);

		// loopback is not announced as interface, so the subnet falls back to /24
		QTRY_COMPARE_WITH_TIMEOUT(computers(directory, QStringLiteral("127.0.0.0/24")).size(), 1, 5000);
	}

	void ignoresComputersWithWrongSecret()
	{
		const auto port = freeUdpPort();

		NetworkDiscoveryConfiguration clientConfiguration(&VeyonCore::config());
		configure(clientConfiguration, port, QStringLiteral("other-secret"), QStringLiteral("Room 2"));
		NetworkDiscoveryResponder responder(clientConfiguration);
		QVERIFY(responder.start());

		NetworkDiscoveryConfiguration masterConfiguration(&VeyonCore::config());
		configure(masterConfiguration, port, QStringLiteral("classroom-secret"), QStringLiteral("Room 2"));
		NetworkDiscoveryDirectory directory(masterConfiguration, nullptr);

		QTest::qWait(1500);
		QVERIFY(locations(directory).isEmpty());
	}

	void removesComputersNotAnswering()
	{
		NetworkDiscoveryConfiguration configuration(&VeyonCore::config());
		configure(configuration, freeUdpPort(), {}, QStringLiteral("Room 3"), 1);

		auto responder = new NetworkDiscoveryResponder(configuration);
		QVERIFY(responder->start());

		NetworkDiscoveryDirectory directory(configuration, nullptr);
		QTRY_COMPARE_WITH_TIMEOUT(computers(directory, QStringLiteral("Room 3")).size(), 1, 5000);

		delete responder;

		QTRY_VERIFY_WITH_TIMEOUT(locations(directory).isEmpty(), 8000);
	}

	void includesBuiltinDirectory()
	{
		const NetworkObject manualLocation(NetworkObject::Type::Location, QStringLiteral("Room 4"));
		const NetworkObject manualComputer(NetworkObject::Type::Host, QStringLiteral("TEACHER-PC"), QStringLiteral("10.1.1.1"),
										   {}, {}, {}, manualLocation.uid());

		NetworkDiscoveryBuiltinDirectoryConfiguration builtinConfiguration(&VeyonCore::config());
		builtinConfiguration.setNetworkObjects(QJsonArray{manualLocation.toJson(), manualComputer.toJson()});

		NetworkDiscoveryConfiguration configuration(&VeyonCore::config());
		configure(configuration, freeUdpPort(), {}, QStringLiteral("room 4"));
		configuration.setIncludeBuiltinDirectory(true);

		NetworkDiscoveryResponder responder(configuration);
		QVERIFY(responder.start());

		NetworkDiscoveryDirectory directory(configuration, nullptr);

		// discovered computer is merged into the manually configured location (case-insensitive name match)
		QTRY_COMPARE_WITH_TIMEOUT(computers(directory, QStringLiteral("Room 4")).size(), 2, 5000);
		QCOMPARE(locations(directory).size(), 1);

		configuration.setIncludeBuiltinDirectory(false);
		builtinConfiguration.setNetworkObjects({});
	}
};

QTEST_GUILESS_MAIN(NetworkDiscoveryTest)
#include "NetworkDiscoveryTest.moc"
