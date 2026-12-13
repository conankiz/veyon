// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigurationPagePluginInterface.h"
#include "NetworkDiscoveryConfiguration.h"
#include "NetworkObjectDirectoryPluginInterface.h"

class NetworkDiscoveryResponder;

class NetworkDiscoveryPlugin : public QObject,
							   PluginInterface,
							   NetworkObjectDirectoryPluginInterface,
							   ConfigurationPagePluginInterface
{
	Q_OBJECT
	Q_PLUGIN_METADATA(IID "io.veyon.Veyon.Plugins.NetworkDiscovery")
	Q_INTERFACES(PluginInterface
					 NetworkObjectDirectoryPluginInterface
						 ConfigurationPagePluginInterface)
public:
	explicit NetworkDiscoveryPlugin(QObject* parent = nullptr);
	~NetworkDiscoveryPlugin() override = default;

	Plugin::Uid uid() const override
	{
		return Plugin::Uid{QStringLiteral("c132f346-2693-406e-be01-ebef43d1a87a")};
	}

	QVersionNumber version() const override
	{
		return QVersionNumber(1, 0);
	}

	QString name() const override
	{
		return QStringLiteral("NetworkDiscovery");
	}

	QString description() const override
	{
		return tr("Network object directory which discovers computers automatically");
	}

	QString vendor() const override
	{
		return QStringLiteral("Veyon Community");
	}

	QString copyright() const override
	{
		return QStringLiteral("Veyon Community");
	}

	QString directoryName() const override
	{
		return tr("Automatic discovery (computers announce themselves in the local network)");
	}

	NetworkObjectDirectory* createNetworkObjectDirectory(QObject* parent) override;

	ConfigurationPage* createConfigurationPage() override;

private:
	void startResponder();

	NetworkDiscoveryConfiguration m_configuration;
	NetworkDiscoveryResponder* m_responder{nullptr};
};
