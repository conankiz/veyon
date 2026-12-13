// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include "Configuration/UiMapping.h"
#include "NetworkDiscoveryConfiguration.h"
#include "NetworkDiscoveryConfigurationPage.h"

#include "ui_NetworkDiscoveryConfigurationPage.h"


NetworkDiscoveryConfigurationPage::NetworkDiscoveryConfigurationPage(NetworkDiscoveryConfiguration& configuration, QWidget* parent) :
	ConfigurationPage(parent),
	ui(new Ui::NetworkDiscoveryConfigurationPage),
	m_configuration(configuration)
{
	ui->setupUi(this);

	Configuration::UiMapping::setFlags(ui->advancedGroupBox, Configuration::Property::Flag::Advanced);
}



NetworkDiscoveryConfigurationPage::~NetworkDiscoveryConfigurationPage()
{
	delete ui;
}



void NetworkDiscoveryConfigurationPage::resetWidgets()
{
	FOREACH_NETWORK_DISCOVERY_CONFIG_PROPERTY(INIT_WIDGET_FROM_PROPERTY);
}



void NetworkDiscoveryConfigurationPage::connectWidgetsToProperties()
{
	FOREACH_NETWORK_DISCOVERY_CONFIG_PROPERTY(CONNECT_WIDGET_TO_PROPERTY)
}



void NetworkDiscoveryConfigurationPage::applyConfiguration()
{
}
