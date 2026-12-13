// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QJsonArray>

#include "Configuration/Password.h"
#include "Configuration/Proxy.h"

#define FOREACH_NETWORK_DISCOVERY_CONFIG_PROPERTY(OP) \
	OP(NetworkDiscoveryConfiguration, m_configuration, bool, responderEnabled, setResponderEnabled, "ResponderEnabled", "NetworkDiscovery", true, Configuration::Property::Flag::Standard) \
	OP(NetworkDiscoveryConfiguration, m_configuration, int, port, setPort, "Port", "NetworkDiscovery", 11500, Configuration::Property::Flag::Standard) \
	OP(NetworkDiscoveryConfiguration, m_configuration, Configuration::Password, sharedSecret, setSharedSecret, "SharedSecret", "NetworkDiscovery", QString(), Configuration::Property::Flag::Standard) \
	OP(NetworkDiscoveryConfiguration, m_configuration, QString, location, setLocation, "Location", "NetworkDiscovery", QString(), Configuration::Property::Flag::Standard) \
	OP(NetworkDiscoveryConfiguration, m_configuration, int, queryInterval, setQueryInterval, "QueryInterval", "NetworkDiscovery", 10, Configuration::Property::Flag::Advanced) \
	OP(NetworkDiscoveryConfiguration, m_configuration, int, offlineTimeout, setOfflineTimeout, "OfflineTimeout", "NetworkDiscovery", 300, Configuration::Property::Flag::Advanced) \
	OP(NetworkDiscoveryConfiguration, m_configuration, QString, additionalBroadcastAddresses, setAdditionalBroadcastAddresses, "AdditionalBroadcastAddresses", "NetworkDiscovery", QString(), Configuration::Property::Flag::Advanced) \
	OP(NetworkDiscoveryConfiguration, m_configuration, bool, includeBuiltinDirectory, setIncludeBuiltinDirectory, "IncludeBuiltinDirectory", "NetworkDiscovery", false, Configuration::Property::Flag::Standard)

DECLARE_CONFIG_PROXY(NetworkDiscoveryConfiguration, FOREACH_NETWORK_DISCOVERY_CONFIG_PROPERTY)

// read-only view on the locations and computers of the builtin directory, used to show them
// together with discovered computers
#define FOREACH_NETWORK_DISCOVERY_BUILTIN_DIRECTORY_PROPERTY(OP) \
	OP(NetworkDiscoveryBuiltinDirectoryConfiguration, m_configuration, QJsonArray, networkObjects, setNetworkObjects, "NetworkObjects", "BuiltinDirectory", QJsonArray(), Configuration::Property::Flag::Hidden)

DECLARE_CONFIG_PROXY(NetworkDiscoveryBuiltinDirectoryConfiguration, FOREACH_NETWORK_DISCOVERY_BUILTIN_DIRECTORY_PROPERTY)
