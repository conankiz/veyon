// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QNetworkInterface>
#include <QProcess>
#include <QTcpSocket>

#include "ComputerControlInterface.h"
#include "FeatureMessage.h"
#include "InternetAccessFeaturePlugin.h"
#include "VeyonMasterInterface.h"
#include "VeyonServerInterface.h"

namespace {

constexpr auto ReapplyInterval = 10000;
constexpr auto EnforceInterval = 5000;
constexpr auto NetshTimeout = 15000;

const auto FirewallRuleName = QStringLiteral("VeyonInternetBlock");

using IPv4Range = QPair<quint32, quint32>;

// all IPv4 addresses except 0.0.0.0/8, 10.0.0.0/8, 127.0.0.0/8, 169.254.0.0/16,
// 172.16.0.0/12, 192.168.0.0/16 and 224.0.0.0/3 (multicast/reserved)
const QList<IPv4Range>& publicIPv4Ranges()
{
	static const QList<IPv4Range> ranges{
		{0x01000000, 0x09ffffff}, // 1.0.0.0-9.255.255.255
		{0x0b000000, 0x7effffff}, // 11.0.0.0-126.255.255.255
		{0x80000000, 0xa9fdffff}, // 128.0.0.0-169.253.255.255
		{0xa9ff0000, 0xac0fffff}, // 169.255.0.0-172.15.255.255
		{0xac200000, 0xc0a7ffff}, // 172.32.0.0-192.167.255.255
		{0xc0a90000, 0xdfffffff}, // 192.169.0.0-223.255.255.255
	};
	return ranges;
}

QList<IPv4Range> subtractRange(const QList<IPv4Range>& ranges, IPv4Range excluded)
{
	QList<IPv4Range> result;
	for (const auto& range : ranges)
	{
		if (excluded.second < range.first || excluded.first > range.second)
		{
			result.append(range);
			continue;
		}
		if (excluded.first > range.first)
		{
			result.append({range.first, excluded.first - 1});
		}
		if (excluded.second < range.second)
		{
			result.append({excluded.second + 1, range.second});
		}
	}
	return result;
}

// networks of this computer (e.g. a classroom LAN using public addresses like 200.200.205.0/24)
// and the given addresses (the teacher computer) stay reachable
[[maybe_unused]] QString blockedIPv4Ranges(const QList<QHostAddress>& allowedAddresses)
{
	auto ranges = publicIPv4Ranges();

	for (const auto& networkInterface : QNetworkInterface::allInterfaces())
	{
		if (networkInterface.flags().testFlag(QNetworkInterface::IsUp) == false ||
			networkInterface.flags().testFlag(QNetworkInterface::IsLoopBack))
		{
			continue;
		}

		for (const auto& entry : networkInterface.addressEntries())
		{
			const auto prefixLength = entry.prefixLength();
			if (entry.ip().protocol() != QAbstractSocket::IPv4Protocol || prefixLength < 16 || prefixLength > 32)
			{
				continue;
			}
			const auto mask = prefixLength == 0 ? 0 : quint32(0xffffffffu << (32 - prefixLength));
			const auto network = entry.ip().toIPv4Address() & mask;
			ranges = subtractRange(ranges, {network, network | ~mask});
		}
	}

	for (const auto& address : allowedAddresses)
	{
		bool isIPv4 = false;
		const auto ipv4 = address.toIPv4Address(&isIPv4);
		if (isIPv4)
		{
			ranges = subtractRange(ranges, {ipv4, ipv4});
		}
	}

	QStringList rangeStrings;
	rangeStrings.reserve(ranges.size());
	for (const auto& range : std::as_const(ranges))
	{
		rangeStrings.append(QStringLiteral("%1-%2").arg(QHostAddress(range.first).toString(),
														QHostAddress(range.second).toString()));
	}

	return rangeStrings.join(QLatin1Char(','));
}

// global unicast IPv6
const auto BlockedIPv6Ranges = QStringLiteral("2000::-3fff:ffff:ffff:ffff:ffff:ffff:ffff:ffff");

#ifdef Q_OS_WIN
int runNetsh(const QStringList& arguments)
{
	QProcess process;
	process.start(QStringLiteral("netsh"), QStringList{QStringLiteral("advfirewall"), QStringLiteral("firewall")} + arguments);
	if (process.waitForFinished(NetshTimeout) == false)
	{
		vWarning() << "netsh timed out" << arguments;
		process.kill();
		process.waitForFinished();
		return -1;
	}

	if (process.exitCode() != 0)
	{
		vDebug() << "netsh exited with code" << process.exitCode() << arguments
				 << process.readAllStandardOutput().trimmed();
	}

	return process.exitCode();
}

QString nameArgument()
{
	return QStringLiteral("name=%1").arg(FirewallRuleName);
}

QStringList enableFirewallArguments()
{
	return {QStringLiteral("advfirewall"), QStringLiteral("set"), QStringLiteral("allprofiles"),
			QStringLiteral("state"), QStringLiteral("on")};
}

bool addRule(const QString& remoteIps)
{
	return runNetsh({QStringLiteral("add"), QStringLiteral("rule"), nameArgument(),
					 QStringLiteral("dir=out"), QStringLiteral("action=block"),
					 QStringLiteral("remoteip=%1").arg(remoteIps),
					 QStringLiteral("profile=any"), QStringLiteral("enable=yes")}) == 0;
}
#endif

}



InternetAccessFeaturePlugin::InternetAccessFeaturePlugin(QObject* parent) :
	QObject(parent),
	m_internetFeature(QStringLiteral("InternetAccess"),
					  Feature::Flag::Action | Feature::Flag::Master,
					  Feature::Uid("b6424923-9a77-4e4d-911c-84cc0d844c5d"),
					  Feature::Uid(),
					  tr("Internet"), {},
					  tr("Block or allow Internet access. Select computers first to apply it only to them, "
						 "otherwise it applies to all computers."),
					  QStringLiteral(":/internetaccess/internet.png")),
	m_blockFeature(QStringLiteral("BlockInternet"),
				   Feature::Flag::Action | Feature::Flag::AllComponents,
				   Feature::Uid("811e0655-ce50-40ed-a078-c9a7be85211c"),
				   m_internetFeature.uid(),
				   tr("Block Internet"), {},
				   tr("Block Internet access. The local network and Veyon keep working."),
				   QStringLiteral(":/internetaccess/internet-block.png")),
	m_allowFeature(QStringLiteral("AllowInternet"),
				   Feature::Flag::Action | Feature::Flag::AllComponents,
				   Feature::Uid("1e1e2dc3-b67b-4891-8333-6d3d9e1ab8c7"),
				   m_internetFeature.uid(),
				   tr("Allow Internet"), {},
				   tr("Allow Internet access again."),
				   QStringLiteral(":/internetaccess/internet-allow.png")),
	m_features({m_internetFeature, m_blockFeature, m_allowFeature})
{
	m_reapplyTimer.setInterval(ReapplyInterval);
	connect(&m_reapplyTimer, &QTimer::timeout, this, &InternetAccessFeaturePlugin::reapplyBlock);

	m_enforceTimer.setInterval(EnforceInterval);
	connect(&m_enforceTimer, &QTimer::timeout, this, &InternetAccessFeaturePlugin::enforceBlock);
}



bool InternetAccessFeaturePlugin::controlFeature(Feature::Uid featureUid, Operation operation,
												 const QVariantMap& arguments,
												 const ComputerControlInterfaceList& computerControlInterfaces)
{
	Q_UNUSED(arguments)

	if (operation != Operation::Start ||
		(featureUid != m_blockFeature.uid() && featureUid != m_allowFeature.uid()))
	{
		return false;
	}

	sendFeatureMessage(FeatureMessage{featureUid, FeatureMessage::Command::Default}, computerControlInterfaces);

	return true;
}



bool InternetAccessFeaturePlugin::startFeature(VeyonMasterInterface& master, const Feature& feature,
											   const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (feature != m_blockFeature && feature != m_allowFeature)
	{
		return false;
	}

	m_master = &master;

	auto targets = computerControlInterfaces;
	// never cut off the teacher computer
	targets.removeLocalHostInterfaces();

	for (const auto& computerControlInterface : std::as_const(targets))
	{
		if (feature == m_blockFeature)
		{
			m_blockedComputers.insert(computerKey(computerControlInterface));
		}
		else
		{
			m_blockedComputers.remove(computerKey(computerControlInterface));
		}
	}

	if (m_blockedComputers.isEmpty())
	{
		m_reapplyTimer.stop();
	}
	else if (m_reapplyTimer.isActive() == false)
	{
		m_reapplyTimer.start();
	}

	return controlFeature(feature.uid(), Operation::Start, {}, targets);
}



bool InternetAccessFeaturePlugin::handleFeatureMessage(VeyonServerInterface& server,
													   const MessageContext& messageContext,
													   const FeatureMessage& message)
{
	Q_UNUSED(server)

	if (message.featureUid() == m_blockFeature.uid())
	{
		// never cut off the computer controlling this one
		if (const auto socket = qobject_cast<QTcpSocket*>(messageContext.ioDevice()); socket)
		{
			bool isIPv4 = false;
			const auto peer = QHostAddress(socket->peerAddress().toIPv4Address(&isIPv4));
			if (isIPv4 && m_allowedAddresses.contains(peer) == false)
			{
				m_allowedAddresses.append(peer);
			}
		}
		setBlocked(applyBlock());
		return true;
	}

	if (message.featureUid() == m_allowFeature.uid())
	{
		removeBlock();
		setBlocked(queryBlocked());
		return true;
	}

	return false;
}



bool InternetAccessFeaturePlugin::isFeatureActive(VeyonServerInterface& server, Feature::Uid featureUid) const
{
	Q_UNUSED(server)

	if (featureUid != m_blockFeature.uid())
	{
		return false;
	}

	if (m_stateQueried == false)
	{
		setBlocked(queryBlocked());
	}

	return m_blocked;
}



QString InternetAccessFeaturePlugin::computerKey(const ComputerControlInterface::Pointer& computerControlInterface)
{
	return computerControlInterface->computer().hostName().toLower();
}



void InternetAccessFeaturePlugin::reapplyBlock()
{
	if (m_master == nullptr || m_blockedComputers.isEmpty())
	{
		return;
	}

	ComputerControlInterfaceList targets;

	for (const auto& computerControlInterface : m_master->allComputerControlInterfaces())
	{
		// state of active features is only reliable once connected and updated at least once
		if (computerControlInterface->state() == ComputerControlInterface::State::Connected &&
			m_blockedComputers.contains(computerKey(computerControlInterface)) &&
			computerControlInterface->activeFeatures().contains(m_blockFeature.uid()) == false)
		{
			targets.append(computerControlInterface);
		}
	}

	targets.removeLocalHostInterfaces();

	if (targets.isEmpty() == false)
	{
		vDebug() << "re-applying Internet block on" << targets.size() << "computer(s)";
		controlFeature(m_blockFeature.uid(), Operation::Start, {}, targets);
	}
}



void InternetAccessFeaturePlugin::setBlocked(bool blocked) const
{
	m_blocked = blocked;
	m_stateQueried = true;

	if (blocked)
	{
		if (m_enforceTimer.isActive() == false)
		{
			m_enforceTimer.start();
		}
	}
	else
	{
		m_enforceTimer.stop();
	}
}



void InternetAccessFeaturePlugin::enforceBlock()
{
#ifdef Q_OS_WIN
	if (m_blocked == false)
	{
		return;
	}

	// asynchronous, so the server's event loop (screen updates etc.) isn't blocked
	auto firewall = new QProcess(this);
	connect(firewall, &QProcess::finished, firewall, &QObject::deleteLater);
	firewall->start(QStringLiteral("netsh"), enableFirewallArguments());

	auto query = new QProcess(this);
	connect(query, &QProcess::finished, this, [this, query](int exitCode) {
		query->deleteLater();
		if (m_blocked && exitCode != 0)
		{
			vWarning() << "Internet block rules were removed - adding them again";
			applyBlock();
		}
	});
	query->start(QStringLiteral("netsh"), {QStringLiteral("advfirewall"), QStringLiteral("firewall"),
										   QStringLiteral("show"), QStringLiteral("rule"), nameArgument()});
#endif
}



bool InternetAccessFeaturePlugin::applyBlock()
{
#ifdef Q_OS_WIN
	// remove any previous rules first so the operation is idempotent
	removeBlock();

	// rules have no effect while the firewall is off
	QProcess::execute(QStringLiteral("netsh"), enableFirewallArguments());

	const auto ipv4Ranges = blockedIPv4Ranges(m_allowedAddresses);
	vDebug() << "blocking" << ipv4Ranges;
	const auto ipv4 = addRule(ipv4Ranges);
	const auto ipv6 = addRule(BlockedIPv6Ranges);

	if (ipv4 == false)
	{
		vCritical() << "failed to add firewall rule for blocking Internet access";
	}
	else
	{
		vInfo() << "Internet access blocked" << (ipv6 ? "" : "(IPv4 only)");
	}

	return ipv4;
#else
	vWarning() << "blocking Internet access is only supported on Windows";
	return false;
#endif
}



bool InternetAccessFeaturePlugin::removeBlock()
{
#ifdef Q_OS_WIN
	// netsh returns an error if no rule matches - that's fine
	runNetsh({QStringLiteral("delete"), QStringLiteral("rule"), nameArgument()});
	vInfo() << "Internet access allowed";
	return true;
#else
	return false;
#endif
}



bool InternetAccessFeaturePlugin::queryBlocked()
{
#ifdef Q_OS_WIN
	return runNetsh({QStringLiteral("show"), QStringLiteral("rule"), nameArgument()}) == 0;
#else
	return false;
#endif
}
