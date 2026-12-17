// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QHostAddress>
#include <QPointer>
#include <QSet>
#include <QTimer>

#include "Feature.h"
#include "FeatureProviderInterface.h"

class VeyonMasterInterface;

// Blocks or allows Internet access on student computers by adding/removing
// outbound Windows Firewall rules for all non-private IP ranges. Traffic inside
// the LAN (10/8, 172.16/12, 192.168/16, link-local, loopback, multicast) stays
// allowed, so Veyon itself keeps working.
class InternetAccessFeaturePlugin : public QObject, PluginInterface, FeatureProviderInterface
{
	Q_OBJECT
	Q_PLUGIN_METADATA(IID "io.veyon.Veyon.Plugins.InternetAccess")
	Q_INTERFACES(PluginInterface FeatureProviderInterface)
public:
	explicit InternetAccessFeaturePlugin(QObject* parent = nullptr);
	~InternetAccessFeaturePlugin() override = default;

	Plugin::Uid uid() const override
	{
		return Plugin::Uid{QStringLiteral("a0e0b3cb-2dcd-42e4-b0ce-dfed1307ebf8")};
	}

	QVersionNumber version() const override
	{
		return QVersionNumber(1, 0);
	}

	QString name() const override
	{
		return QStringLiteral("InternetAccess");
	}

	QString description() const override
	{
		return tr("Block or allow Internet access on computers");
	}

	QString vendor() const override
	{
		return QStringLiteral("Veyon Community");
	}

	QString copyright() const override
	{
		return QStringLiteral("Veyon Community");
	}

	const FeatureList& featureList() const override
	{
		return m_features;
	}

	bool controlFeature(Feature::Uid featureUid, Operation operation, const QVariantMap& arguments,
						const ComputerControlInterfaceList& computerControlInterfaces) override;

	bool startFeature(VeyonMasterInterface& master, const Feature& feature,
					  const ComputerControlInterfaceList& computerControlInterfaces) override;

	bool handleFeatureMessage(VeyonServerInterface& server,
							  const MessageContext& messageContext,
							  const FeatureMessage& message) override;

	bool isFeatureActive(VeyonServerInterface& server, Feature::Uid featureUid) const override;

private:
	static QString computerKey(const ComputerControlInterface::Pointer& computerControlInterface);
	void reapplyBlock();
	void enforceBlock();
	void setBlocked(bool blocked) const;

	bool applyBlock();
	static bool removeBlock();
	static bool queryBlocked();

	const Feature m_internetFeature;
	const Feature m_blockFeature;
	const Feature m_allowFeature;
	const FeatureList m_features;

	// master side: computers the teacher blocked, re-blocked automatically
	// e.g. after a reboot of a computer protected by Shadow Defender
	VeyonMasterInterface* m_master{nullptr};
	QSet<QString> m_blockedComputers;
	QTimer m_reapplyTimer;

	// server side: cached firewall state (isFeatureActive() is polled frequently)
	mutable bool m_stateQueried{false};
	mutable bool m_blocked{false};
	QList<QHostAddress> m_allowedAddresses;
	// while blocked: keep Windows Firewall on and the rules in place, even if a user with
	// administrator rights turns the firewall off or deletes the rules
	mutable QTimer m_enforceTimer;
};
