// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigurationPage.h"

namespace Ui {
class NetworkDiscoveryConfigurationPage;
}

class NetworkDiscoveryConfiguration;

class NetworkDiscoveryConfigurationPage : public ConfigurationPage
{
	Q_OBJECT
public:
	explicit NetworkDiscoveryConfigurationPage(NetworkDiscoveryConfiguration& configuration, QWidget* parent = nullptr);
	~NetworkDiscoveryConfigurationPage() override;

	void resetWidgets() override;
	void connectWidgetsToProperties() override;
	void applyConfiguration() override;

private:
	Ui::NetworkDiscoveryConfigurationPage* ui;

	NetworkDiscoveryConfiguration& m_configuration;
};
