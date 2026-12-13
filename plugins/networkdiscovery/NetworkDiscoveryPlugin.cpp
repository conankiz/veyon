// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include "NetworkDiscoveryConfigurationPage.h"
#include "NetworkDiscoveryDirectory.h"
#include "NetworkDiscoveryPlugin.h"
#include "NetworkDiscoveryResponder.h"
#include "VeyonConfiguration.h"


NetworkDiscoveryPlugin::NetworkDiscoveryPlugin(QObject* parent) :
	QObject(parent),
	m_configuration(&VeyonCore::config())
{
	// the Veyon Server already has a firewall exception for incoming connections
	if (VeyonCore::component() == VeyonCore::Component::Server &&
		m_configuration.responderEnabled())
	{
		connect(VeyonCore::instance(), &VeyonCore::initialized,
				this, &NetworkDiscoveryPlugin::startResponder);
	}
}



NetworkObjectDirectory* NetworkDiscoveryPlugin::createNetworkObjectDirectory(QObject* parent)
{
	return new NetworkDiscoveryDirectory(m_configuration, parent);
}



ConfigurationPage* NetworkDiscoveryPlugin::createConfigurationPage()
{
	return new NetworkDiscoveryConfigurationPage(m_configuration);
}



void NetworkDiscoveryPlugin::startResponder()
{
	if (m_responder == nullptr)
	{
		m_responder = new NetworkDiscoveryResponder(m_configuration, this);
		m_responder->start();
	}
}
