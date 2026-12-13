include(BuildVeyonPlugin)

build_veyon_plugin(networkdiscovery
	NAME NetworkDiscovery
	SOURCES
	NetworkDiscoveryPlugin.cpp
	NetworkDiscoveryPlugin.h
	NetworkDiscoveryConfiguration.cpp
	NetworkDiscoveryConfiguration.h
	NetworkDiscoveryConfigurationPage.cpp
	NetworkDiscoveryConfigurationPage.h
	NetworkDiscoveryConfigurationPage.ui
	NetworkDiscoveryDirectory.cpp
	NetworkDiscoveryDirectory.h
	NetworkDiscoveryProtocol.cpp
	NetworkDiscoveryProtocol.h
	NetworkDiscoveryResponder.cpp
	NetworkDiscoveryResponder.h
	networkdiscovery.qrc
	)
