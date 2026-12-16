// SPDX-FileCopyrightText: 2017-2026 Tobias Junghans <tobydox@veyon.io>
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCoreApplication>
#include <QInputDialog>
#include <QMessageBox>
#include <QScreen>

#include "AuthenticationCredentials.h"
#include "Computer.h"
#include "ComputerControlInterface.h"
#include "CryptoCore.h"
#include "DemoClient.h"
#include "DemoConfigurationPage.h"
#include "DemoFeaturePlugin.h"
#include "DemoServer.h"
#include "DemoWindowList.h"
#include "FeatureWorkerManager.h"
#include "HostAddress.h"
#include "Logger.h"
#include "PlatformPluginInterface.h"
#include "PlatformSessionFunctions.h"
#include "VeyonConfiguration.h"
#include "VeyonMasterInterface.h"
#include "VeyonServerInterface.h"


DemoFeaturePlugin::DemoFeaturePlugin(QObject* parent) :
	QObject(parent),
	m_demoFeature(QStringLiteral("Demo"),
				  Feature::Flag::Mode | Feature::Flag::AllComponents,
				  Feature::Uid("6f4cd922-b63e-40bf-9451-536065c7cdf9"),
				  Feature::Uid(),
				  tr("Demo"), tr("Stop demo"),
				  tr("Share your screen or allow a user to share his screen with other users."),
				  QStringLiteral(":/demo/demo.png")),
	m_demoClientFullScreenFeature(QStringLiteral("FullScreenDemo"),
								  Feature::Flag::Meta | Feature::Flag::AllComponents,
								  Feature::Uid("7b6231bd-eb89-45d3-af32-f70663b2f878"),
								  {}, tr("Full screen demo"), {}, {}),
	m_demoClientWindowFeature(QStringLiteral("WindowDemo"),
							  Feature::Flag::Meta | Feature::Flag::AllComponents,
							  Feature::Uid("ae45c3db-dc2e-4204-ae8b-374cdab8c62c"),
							  {}, tr("Window demo"), {}, {}),
	m_shareOwnScreenFullScreenFeature(QStringLiteral("ShareOwnScreenFullScreen"),
									  Feature::Flag::Mode | Feature::Flag::AllComponents,
									  Feature::Uid("07b375e1-8ab6-4b48-bcb7-75fb3d56035b"),
									  m_demoFeature.uid(),
									  tr("Share your own screen in fullscreen mode"), {},
									  tr("In this mode your screen is being displayed in "
										 "full screen mode on all computers while the input "
										 "devices of the users are locked."),
									  QStringLiteral(":/demo/presentation-fullscreen.png")),
	m_shareOwnScreenWindowFeature(QStringLiteral("ShareOwnScreenWindow"),
								  Feature::Flag::Mode | Feature::Flag::AllComponents,
								  Feature::Uid("68c55fb9-127e-4c9f-9c90-28b998bf1a47"),
								  m_demoFeature.uid(),
								  tr("Share your own screen in a window"), {},
								  tr("In this mode your screen being displayed in a "
									 "window on all computers. The users are "
									 "able to switch to other windows as needed."),
								  QStringLiteral(":/demo/presentation-window.png")),
	m_shareUserScreenFullScreenFeature(QStringLiteral("ShareUserScreenFullScreen"),
									   Feature::Flag::Mode | Feature::Flag::AllComponents,
									   Feature::Uid("b4e542e2-1deb-48ac-910a-bbf8ac9a0bde"),
									   m_demoFeature.uid(),
									   tr("Share selected user's screen in fullscreen mode"), {},
									   tr("In this mode the screen of the selected user is being displayed "
										  "in full screen mode on all computers while the input "
										  "devices of the users are locked."),
									   QStringLiteral(":/demo/presentation-fullscreen.png")),
	m_shareUserScreenWindowFeature(QStringLiteral("ShareUserScreenWindow"),
								   Feature::Flag::Mode | Feature::Flag::AllComponents,
								   Feature::Uid("ebfc5ec4-f725-4bfc-a93a-c6d4864c6806"),
								   m_demoFeature.uid(),
								   tr("Share selected user's screen in a window"), {},
								   tr("In this mode the screen of the selected user being displayed "
									  "in a window on all computers. The users are "
									  "able to switch to other windows as needed."),
								   QStringLiteral(":/demo/presentation-window.png")),
	m_demoServerFeature(QStringLiteral("DemoServer"),
						Feature::Flag::Session | Feature::Flag::Service | Feature::Flag::Worker,
						Feature::Uid("e4b6e743-1f5b-491d-9364-e091086200f4"),
						m_demoFeature.uid(),
						{}, {}, {}),
	m_staticFeatures({m_demoFeature, m_demoServerFeature,
					  m_demoClientFullScreenFeature, m_demoClientWindowFeature,
					  m_shareOwnScreenFullScreenFeature, m_shareOwnScreenWindowFeature,
					  m_shareUserScreenFullScreenFeature, m_shareUserScreenWindowFeature}),
	m_demoAccessToken(CryptoCore::generateChallenge()),
	m_configuration(&VeyonCore::config()),
	m_demoServer(nullptr),
	m_demoClient(nullptr)
{
	connect(qGuiApp, &QGuiApplication::screenAdded, this, &DemoFeaturePlugin::addScreen);
	connect(qGuiApp, &QGuiApplication::screenRemoved, this, &DemoFeaturePlugin::removeScreen);
	connect(&m_demoServerControlTimer, &QTimer::timeout, this, &DemoFeaturePlugin::controlDemoServer);
	connect(&m_windowTrackingTimer, &QTimer::timeout, this, &DemoFeaturePlugin::trackSharedWindow);

	updateFeatures();
}



Feature::Uid DemoFeaturePlugin::metaFeature(Feature::Uid featureUid) const
{
	if (featureUid == m_shareOwnScreenFullScreenFeature.uid() ||
		featureUid == m_shareUserScreenFullScreenFeature.uid())
	{
		return m_demoClientFullScreenFeature.uid();
	}
	else if (featureUid == m_shareOwnScreenWindowFeature.uid() ||
			 featureUid == m_shareUserScreenWindowFeature.uid())
	{
		return m_demoClientWindowFeature.uid();
	}

	return FeatureProviderInterface::metaFeature(featureUid);
}



QStringList DemoFeaturePlugin::sensitiveArguments(Feature::Uid featureUid) const
{
	if (hasFeature(featureUid))
	{
		return sensitiveArgumentKeys({Argument::DemoAccessToken, Argument::VncServerPassword});
	}

	return {};
}



bool DemoFeaturePlugin::controlFeature(Feature::Uid featureUid,
									   Operation operation,
									   const QVariantMap& arguments,
									   const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (featureUid == m_demoServerFeature.uid())
	{
		// controlFeature() may be called from a different thread (e.g. by the WebAPI plugin) than the
		// one the control timer runs in, so the demo server state is protected by a mutex
		if (operation == Operation::Start)
		{
			{
				QMutexLocker locker(&m_demoServerMutex);
				m_demoServerArguments = arguments;
				m_demoServerControlInterfaces = computerControlInterfaces;
			}
			setDemoServerActive(true);
			// send the start command right away since the control timer only repeats it
			controlDemoServer();
		}
		else if (operation == Operation::Stop)
		{
			setDemoServerActive(false);
			{
				QMutexLocker locker(&m_demoServerMutex);
				m_demoServerControlInterfaces = computerControlInterfaces;
			}
			controlDemoServer();
			QMutexLocker locker(&m_demoServerMutex);
			m_demoServerControlInterfaces.clear();
		}
		else
		{
			return false;
		}

		return true;
	}

	if (featureUid == m_demoClientFullScreenFeature.uid() || featureUid == m_demoClientWindowFeature.uid())
	{
		return controlDemoClient(featureUid, operation, arguments, computerControlInterfaces);
	}

	return false;
}



bool DemoFeaturePlugin::startFeature(VeyonMasterInterface& master, const Feature& feature,
									 const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (feature == m_shareOwnScreenWindowFeature || feature == m_shareOwnScreenFullScreenFeature)
	{
		const auto demoClientFeatureUid = feature == m_shareOwnScreenFullScreenFeature ?
											  m_demoClientFullScreenFeature.uid() : m_demoClientWindowFeature.uid();

		if (m_sharedWindow)
		{
			// a minimized window can't be shown
			DemoWindowList::restore(m_sharedWindow);
		}

		// stop demo servers which may have been left running by an earlier demo of a user's screen - but not
		// on this computer, whose demo server is started below
		auto remoteComputerControlInterfaces = computerControlInterfaces;
		remoteComputerControlInterfaces.removeLocalHostInterfaces();
		sendFeatureMessage(FeatureMessage{m_demoServerFeature.uid(), FeatureCommand::StopDemoServer},
						   remoteComputerControlInterfaces);

		// start demo clients
		controlFeature(demoClientFeatureUid, Operation::Start, {}, computerControlInterfaces);

		if (m_sharedWindow)
		{
			startWindowTracking(demoClientFeatureUid, computerControlInterfaces);
		}

		// start demo server
		controlFeature(m_demoServerFeature.uid(), Operation::Start, {},
					   {master.localSessionControlInterface().weakPointer()});

		return true;
	}

	if (feature == m_shareUserScreenWindowFeature || feature == m_shareUserScreenFullScreenFeature)
	{
		const auto selectedComputerControlInterfaces = master.selectedComputerControlInterfaces();
		if (selectedComputerControlInterfaces.size() < 1)
		{
			QMessageBox::critical(master.mainWindow(), feature.name(),
								  tr("Please select a user screen to share."));
			return true;
		}

		if (selectedComputerControlInterfaces.size() > 1)
		{
			QMessageBox::critical(master.mainWindow(), feature.name(),
								  tr("Please select only one user screen to share."));
			return true;
		}

		auto vncServerPortOffset = 0;
		auto demoServerPort = VeyonCore::config().demoServerPort();

		const auto& demoServerInterface = selectedComputerControlInterfaces.constFirst();
		const auto demoServerHost = demoServerInterface->computer().hostName();
		const auto primaryServerPort = HostAddress::parsePortNumber(demoServerHost);

		if (primaryServerPort > 0)
		{
			const auto sessionId = primaryServerPort - VeyonCore::config().veyonServerPort();
			vncServerPortOffset = sessionId;
			demoServerPort += sessionId;
		}

		// start demo clients
		auto userDemoControlInterfaces = computerControlInterfaces;

		// while computers are selected, Veyon Master only passes the selected computers - i.e. just the
		// one whose screen is to be shared - so show it on all computers instead, as the feature promises
		if (m_userScreenDemoClients.isEmpty() &&
			userDemoControlInterfaces == selectedComputerControlInterfaces)
		{
			userDemoControlInterfaces = master.filteredComputerControlInterfaces();
		}

		userDemoControlInterfaces.removeAll(demoServerInterface);

		// never send a (potentially fullscreen) demo client to the master
		// computer itself: it is listed as a regular room computer but has to
		// keep control over the running demonstration - it receives a dedicated
		// window demo below instead
		userDemoControlInterfaces.removeLocalHostInterfaces();

		const QVariantMap demoClientArgs{
			{argToString(Argument::DemoServerHost), HostAddress::parseHost(demoServerHost)},
			{argToString(Argument::DemoServerPort), demoServerPort},
		};

		// stop demo servers which may have been left running by an earlier demo of another user's screen
		sendFeatureMessage(FeatureMessage{m_demoServerFeature.uid(), FeatureCommand::StopDemoServer},
						   userDemoControlInterfaces);

		controlFeature(feature == m_shareUserScreenFullScreenFeature ? m_demoClientFullScreenFeature.uid() : m_demoClientWindowFeature.uid(),
					   Operation::Start, demoClientArgs, userDemoControlInterfaces);

		for (const auto& computerControlInterface : std::as_const(userDemoControlInterfaces))
		{
			if (m_userScreenDemoClients.contains(computerControlInterface) == false)
			{
				m_userScreenDemoClients.append(computerControlInterface);
			}
		}

		controlFeature(m_demoClientWindowFeature.uid(), Operation::Start, demoClientArgs,
					   {master.localSessionControlInterface().weakPointer()});

		// start demo server
		controlFeature(m_demoServerFeature.uid(), Operation::Start,
					   {
						   {argToString(Argument::VncServerPortOffset), vncServerPortOffset},
						   {argToString(Argument::DemoServerPort), demoServerPort},
					   },
					   selectedComputerControlInterfaces);

		return true;
	}

	if (feature.uid() == m_windowSelectionFeatureUid)
	{
		selectWindow(master);
		updateFeatures();
		return false;
	}

	const auto screenIndex = m_screenSelectionFeatures.indexOf(feature);
	if (screenIndex >= 0)
	{
		m_screenSelection = screenIndex;
		m_sharedWindow = 0;
		m_sharedWindowTitle.clear();

		updateFeatures();
	}

	return false;
}



bool DemoFeaturePlugin::stopFeature(VeyonMasterInterface& master, const Feature& feature,
									const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (feature == m_demoFeature ||
		feature == m_shareOwnScreenWindowFeature || feature == m_shareOwnScreenFullScreenFeature ||
		feature == m_shareUserScreenWindowFeature || feature == m_shareUserScreenFullScreenFeature)
	{
		// also stop the demo clients showing a user's screen which have been started on other computers
		// than the ones passed (see startFeature())
		auto demoClientControlInterfaces = computerControlInterfaces;
		for (const auto& computerControlInterface : std::as_const(m_userScreenDemoClients))
		{
			if (demoClientControlInterfaces.contains(computerControlInterface) == false)
			{
				demoClientControlInterfaces.append(computerControlInterface);
			}
		}
		m_userScreenDemoClients.clear();

		controlFeature(m_demoClientFullScreenFeature.uid(), Operation::Stop, {}, demoClientControlInterfaces);
		controlFeature(m_demoClientWindowFeature.uid(), Operation::Stop, {}, demoClientControlInterfaces);

		controlFeature(m_demoClientWindowFeature.uid(), Operation::Stop, {},
					   {master.localSessionControlInterface().weakPointer()});

		stopWindowTracking(computerControlInterfaces);

		// no demo clients left?
		if (m_demoServerClients.isEmpty())
		{
			// then we can stop the server
			setDemoServerActive(false);

			// reset demo access token
			m_demoAccessToken = CryptoCore::generateChallenge();
		}

		controlDemoServer();

		return true;
	}

	return false;
}



bool DemoFeaturePlugin::handleFeatureMessage(VeyonServerInterface& server,
											 const MessageContext& messageContext,
											 const FeatureMessage& message)
{
	if (message.featureUid() == m_demoServerFeature.uid())
	{
		if (message.command<FeatureCommand>() == FeatureCommand::StartDemoServer)
		{
			// add VNC server password to message
			server.featureWorkerManager().sendMessageToManagedSystemWorker(
				FeatureMessage{message}
					.addArgument(Argument::VncServerPassword, VeyonCore::authenticationCredentials().internalVncServerPassword().toByteArray())
					.addArgument(Argument::VncServerPort, server.vncServerBasePort() + message.argument(Argument::VncServerPortOffset).toInt()));
		}
		else if (message.command<FeatureCommand>() != FeatureCommand::StopDemoServer ||
				 server.featureWorkerManager().isWorkerRunning(m_demoServerFeature.uid()))
		{
			// forward message to worker
			server.featureWorkerManager().sendMessageToManagedSystemWorker(message);
		}

		return true;
	}

	if (message.featureUid() == m_demoClientFullScreenFeature.uid() ||
		message.featureUid() == m_demoClientWindowFeature.uid())
	{
		if (message.command<FeatureCommand>() == FeatureCommand::UpdateViewport)
		{
			// only for a running demo client - never start one for it
			if (server.featureWorkerManager().isWorkerRunning(message.featureUid()))
			{
				server.featureWorkerManager().sendMessageToManagedSystemWorker(message);
			}
			return true;
		}

		auto socket = qobject_cast<QTcpSocket*>(messageContext.ioDevice());
		if (socket == nullptr)
		{
			vCritical() << "invalid socket";
			return false;
		}

		// a fullscreen demo must never lock the computer the Veyon Master giving the demo runs on - this
		// used to be detected by a running demo server, which however also kept a computer from receiving
		// any fullscreen demo when a demo server from an earlier demo of its user's screen was left running
		// (e.g. after the master was closed during the demo) - exception: debug mode
		if (message.featureUid() == m_demoClientFullScreenFeature.uid() &&
			message.command<FeatureCommand>() == FeatureCommand::StartDemoClient &&
			HostAddress(socket->peerAddress().toString()).isLocalHost() &&
			VeyonCore::config().logLevel() < Logger::LogLevel::Debug)
		{
			return false;
		}

		if (message.command<FeatureCommand>() == FeatureCommand::StopDemoClient &&
			server.featureWorkerManager().isWorkerRunning(message.featureUid()) == false)
		{
			return true;
		}

		if (VeyonCore::platform().sessionFunctions().currentSessionHasUser() == false)
		{
			vDebug() << "not starting demo client since not running in a user session";
			return true;
		}

		if (message.command<FeatureCommand>() == FeatureCommand::StartDemoClient &&
			message.argument(Argument::DemoServerHost).toString().isEmpty())
		{
			// set the peer address as demo server host
			server.featureWorkerManager().sendMessageToManagedSystemWorker(
				FeatureMessage{message}
					.addArgument(Argument::DemoServerHost, socket->peerAddress().toString()));
		}
		else
		{
			// forward message to worker
			server.featureWorkerManager().sendMessageToManagedSystemWorker(message);
		}

		return true;
	}

	return false;
}



bool DemoFeaturePlugin::handleFeatureMessage(VeyonWorkerInterface& worker, const FeatureMessage& message)
{
	Q_UNUSED(worker)

	if (message.featureUid() == m_demoServerFeature.uid())
	{
		switch (message.command<FeatureCommand>())
		{
		case FeatureCommand::StartDemoServer:
			if (m_demoServer == nullptr)
			{
				m_demoServer = new DemoServer(message.argument(Argument::VncServerPort).toInt(),
											  message.argument(Argument::VncServerPassword).toByteArray(),
											  message.argument(Argument::DemoAccessToken).toByteArray(),
											  m_configuration,
											  message.argument(Argument::DemoServerPort).toInt(),
											  this);
			}
			return true;

		case FeatureCommand::StopDemoServer:
			if (m_demoServer)
			{
				m_demoServer->terminate();
			}
			m_demoServer = nullptr;

			QCoreApplication::quit();

			return true;

		default:
			break;
		}
	}
	else if (message.featureUid() == m_demoClientFullScreenFeature.uid() ||
			 message.featureUid() == m_demoClientWindowFeature.uid())
	{
		switch (message.command<FeatureCommand>())
		{
		case FeatureCommand::StartDemoClient:
			VeyonCore::authenticationCredentials().setToken(message.argument(Argument::DemoAccessToken).toByteArray());

			if (m_demoClient == nullptr)
			{
				const auto demoServerHost = message.argument(Argument::DemoServerHost).toString();
				const auto demoServerPort = message.argument(Argument::DemoServerPort).toInt();
				const auto isFullscreenDemo = message.featureUid() == m_demoClientFullScreenFeature.uid();
				const auto viewport = message.argument(Argument::Viewport).toRect();

				vDebug() << "connecting with master" << demoServerHost;
				m_demoClient = new DemoClient(demoServerHost, demoServerPort, isFullscreenDemo, viewport);
			}
			return true;

		case FeatureCommand::UpdateViewport:
			if (m_demoClient)
			{
				m_demoClient->setViewport(message.argument(Argument::Viewport).toRect());
				m_demoClient->setHidden(message.argument(Argument::ViewportHidden).toBool());
			}
			return true;

		case FeatureCommand::StopDemoClient:
			delete m_demoClient;
			m_demoClient = nullptr;

			QCoreApplication::quit();

			return true;

		default:
			break;
		}
	}

	return false;
}



bool DemoFeaturePlugin::isFeatureActive(VeyonServerInterface& server, Feature::Uid featureUid) const
{
	return featureUid == m_demoFeature.uid() &&
		(server.featureWorkerManager().isWorkerRunning(m_demoClientFullScreenFeature.uid()) ||
		 server.featureWorkerManager().isWorkerRunning(m_demoClientWindowFeature.uid()));
}



ConfigurationPage* DemoFeaturePlugin::createConfigurationPage()
{
	return new DemoConfigurationPage(m_configuration);
}



void DemoFeaturePlugin::addScreen(QScreen* screen)
{
	m_screens = QGuiApplication::screens();

	const auto screenIndex = m_screens.indexOf(screen) + 1;
	if (m_screenSelection > ScreenSelectionNone &&
		screenIndex <= m_screenSelection)
	{
		m_screenSelection++;
	}

	updateFeatures();
}



void DemoFeaturePlugin::removeScreen(QScreen* screen)
{
	const auto screenIndex = m_screens.indexOf(screen) + 1;
	if (screenIndex == m_screenSelection)
	{
		m_screenSelection = ScreenSelectionNone;
	}

	m_screens = QGuiApplication::screens();

	m_screenSelection = qMin(m_screenSelection, m_screens.size());

	updateFeatures();
}



void DemoFeaturePlugin::updateFeatures()
{
	m_screenSelectionFeatures.clear();

	const auto windowSelected = m_sharedWindow != 0;

	if (m_screens.size() > 1 || isWindowSharingSupported())
	{
		m_screenSelectionFeatures.reserve(m_screens.size() + 2);

		auto allScreensFlags = Feature::Flag::Option | Feature::Flag::Master;
		if (m_screenSelection <= ScreenSelectionNone && windowSelected == false)
		{
			allScreensFlags |= Feature::Flag::Checked;
		}

		m_screenSelectionFeatures.append(Feature{QStringLiteral("DemoAllScreens"),
												 allScreensFlags,
												 Feature::Uid("2aca1e9f-25f9-4d0f-9729-01b03c80ab28"),
												 m_demoFeature.uid(),
												 tr("All screens"),
												 {},
												 {},
												 {}});

		int index = 1;
		for (auto screen : std::as_const(m_screens))
		{
			if (m_screens.size() <= 1)
			{
				break;
			}

			const auto name = QStringLiteral("DemoScreen%1").arg(index);
			const auto screenName = VeyonCore::screenName(*screen, index);

			auto flags = Feature::Flag::Option | Feature::Flag::Master;
			if (index == m_screenSelection && windowSelected == false)
			{
				flags |= Feature::Flag::Checked;
			}

			m_screenSelectionFeatures.append(Feature{name, flags, Feature::Uid::createUuidV5(m_demoFeature.uid(), name), m_demoFeature.uid(), screenName, {}, {}, {}});
			++index;
		}

		if (isWindowSharingSupported())
		{
			auto flags = Feature::Flag::Option | Feature::Flag::Master;
			if (windowSelected)
			{
				flags |= Feature::Flag::Checked;
			}

			const auto displayName = windowSelected ? tr("Window: %1").arg(m_sharedWindowTitle.left(60))
													: tr("Select window...");
			m_screenSelectionFeatures.append(Feature{QStringLiteral("DemoWindow"), flags, m_windowSelectionFeatureUid,
													 m_demoFeature.uid(), displayName, {}, {}, {}});
		}
	}

	m_features = m_staticFeatures + m_screenSelectionFeatures;

	const auto master = VeyonCore::instance()->findChild<VeyonMasterInterface*>();
	if (master)
	{
		master->reloadSubFeatures();
	}
}



QRect DemoFeaturePlugin::viewportFromScreenSelection() const
{
	if (m_sharedWindow)
	{
		const auto viewport = sharedWindowViewport();
		if (viewport.isEmpty() == false)
		{
			return viewport;
		}
		vWarning() << "shared window not available, sharing all screens";
	}

	if (m_screenSelection <= ScreenSelectionNone)
	{
		return {};
	}

	QPoint minimumScreenPosition{};
	for (const auto* screen : m_screens)
	{
		minimumScreenPosition.setX(qMin(minimumScreenPosition.x(), screen->geometry().x()));
		minimumScreenPosition.setY(qMin(minimumScreenPosition.y(), screen->geometry().y()));
	}

	const auto screen = m_screens.value(m_screenSelection - 1);
	if (screen)
	{
		// QScreen::geometry() keeps the native position of the screen but scales its size by the
		// screen's scale factor, while the demo framebuffer always has native pixels
		const auto geometry = screen->geometry();
		return QRect{geometry.topLeft(), geometry.size() * screen->devicePixelRatio()}.translated(-minimumScreenPosition);
	}

	return {};
}



bool DemoFeaturePlugin::isWindowSharingSupported()
{
#ifdef Q_OS_WIN
	return true;
#else
	return false;
#endif
}



bool DemoFeaturePlugin::selectWindow(VeyonMasterInterface& master)
{
	const auto windows = DemoWindowList::windows(static_cast<unsigned long>(QCoreApplication::applicationPid()));
	if (windows.empty())
	{
		QMessageBox::information(master.mainWindow(), tr("Share window"), tr("No window found which could be shared."));
		return false;
	}

	QStringList titles;
	titles.reserve(static_cast<int>(windows.size()));
	int current = 0;
	for (const auto& window : windows)
	{
		if (window.handle == m_sharedWindow)
		{
			current = titles.size();
		}
		titles.append(QString::fromStdWString(window.title));
	}

	bool ok = false;
	const auto title = QInputDialog::getItem(master.mainWindow(), tr("Share window"),
											 tr("Only the selected window will be shown to the users:"),
											 titles, current, false, &ok);
	const auto index = titles.indexOf(title);
	if (ok == false || index < 0)
	{
		return false;
	}

	m_sharedWindow = windows[static_cast<size_t>(index)].handle;
	m_sharedWindowTitle = title;

	return true;
}



QRect DemoFeaturePlugin::sharedWindowViewport() const
{
	const auto rect = DemoWindowList::framebufferRect(m_sharedWindow);
	if (rect.isEmpty())
	{
		return {};
	}

	return QRect{QPoint{rect.left, rect.top}, QSize{rect.right - rect.left, rect.bottom - rect.top}};
}



void DemoFeaturePlugin::startWindowTracking(Feature::Uid demoClientFeatureUid,
											const ComputerControlInterfaceList& computerControlInterfaces)
{
	m_trackedDemoClientFeatureUid = demoClientFeatureUid;
	for (const auto& computerControlInterface : computerControlInterfaces)
	{
		if (m_trackedDemoClients.contains(computerControlInterface) == false)
		{
			m_trackedDemoClients.append(computerControlInterface);
		}
	}

	m_trackedViewport = sharedWindowViewport();
	m_trackedWindowHidden = false;
	m_windowTrackingTimer.start(WindowTrackingInterval);
	trackSharedWindow();
}



void DemoFeaturePlugin::stopWindowTracking(const ComputerControlInterfaceList& computerControlInterfaces)
{
	for (const auto& computerControlInterface : computerControlInterfaces)
	{
		m_trackedDemoClients.removeAll(computerControlInterface);
	}

	if (m_trackedDemoClients.isEmpty())
	{
		m_windowTrackingTimer.stop();
		m_trackedViewport = {};
	}
}



void DemoFeaturePlugin::trackSharedWindow()
{
	if (m_trackedDemoClients.isEmpty() || m_sharedWindow == 0)
	{
		m_windowTrackingTimer.stop();
		return;
	}

	// while the window is minimized, closed or covered by another window, the users would see other
	// content in its area: hide the demo then, keeping the last area
	const auto viewport = sharedWindowViewport();
	const auto hidden = viewport.isEmpty() || DemoWindowList::isCovered(m_sharedWindow);
	const auto newViewport = viewport.isEmpty() ? m_trackedViewport : viewport;

	if (newViewport == m_trackedViewport && hidden == m_trackedWindowHidden)
	{
		return;
	}

	m_trackedViewport = newViewport;
	m_trackedWindowHidden = hidden;

	sendFeatureMessage(FeatureMessage{m_trackedDemoClientFeatureUid, FeatureCommand::UpdateViewport}
						   .addArgument(Argument::Viewport, m_trackedViewport)
						   .addArgument(Argument::ViewportHidden, hidden),
					   m_trackedDemoClients);
}



void DemoFeaturePlugin::setDemoServerActive(bool active)
{
	{
		QMutexLocker locker(&m_demoServerMutex);
		m_demoServerActive = active;
	}

	// controlFeature() may be called from a different thread (e.g. by the WebAPI plugin)
	// while timers can only be started and stopped from the thread they belong to - don't block
	// since that thread may not run an event loop (e.g. in the Windows service), in which case
	// the timer never fires and StartDemoServer is only sent once by controlFeature()
	QMetaObject::invokeMethod(&m_demoServerControlTimer, [this, active]() {
		if (active)
		{
			m_demoServerControlTimer.start(DemoServerControlInterval);
		}
		else
		{
			m_demoServerControlTimer.stop();
		}
	});
}



void DemoFeaturePlugin::controlDemoServer()
{
	bool demoServerActive = false;
	QVariantMap demoServerArguments;
	ComputerControlInterfaceList demoServerControlInterfaces;
	{
		QMutexLocker locker(&m_demoServerMutex);
		demoServerActive = m_demoServerActive;
		demoServerArguments = m_demoServerArguments;
		demoServerControlInterfaces = m_demoServerControlInterfaces;
	}

	if (demoServerActive)
	{
		const auto demoServerPort = demoServerArguments.value(argToString(Argument::DemoServerPort),
																VeyonCore::config().demoServerPort() + VeyonCore::sessionId())
										.toInt();
		const auto vncServerPortOffset = demoServerArguments.value(argToString(Argument::VncServerPortOffset),
																	 VeyonCore::sessionId())
											 .toInt();
		const auto demoAccessToken = demoServerArguments.value(argToString(Argument::DemoAccessToken),
																 m_demoAccessToken.toByteArray())
										 .toByteArray();

		sendFeatureMessage(FeatureMessage{m_demoServerFeature.uid(), FeatureCommand::StartDemoServer}
							   .addArgument(Argument::DemoAccessToken, demoAccessToken)
							   .addArgument(Argument::VncServerPortOffset, vncServerPortOffset)
							   .addArgument(Argument::DemoServerPort, demoServerPort),
						   demoServerControlInterfaces);
	}
	else
	{
		sendFeatureMessage(FeatureMessage{m_demoServerFeature.uid(), FeatureCommand::StopDemoServer},
						   demoServerControlInterfaces);
	}
}



bool DemoFeaturePlugin::controlDemoClient(Feature::Uid featureUid, Operation operation, const QVariantMap& arguments,
										  const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (operation == Operation::Start)
	{
		const auto demoAccessToken = arguments.value(argToString(Argument::DemoAccessToken),
													 m_demoAccessToken.toByteArray())
										 .toByteArray();
		const auto demoServerHost = arguments.value(argToString(Argument::DemoServerHost)).toString();
		const auto demoServerPort = arguments.value(argToString(Argument::DemoServerPort),
													VeyonCore::config().demoServerPort() + VeyonCore::sessionId())
										.toInt();

		QRect viewport{
			arguments.value(argToString(Argument::ViewportX)).toInt(),
			arguments.value(argToString(Argument::ViewportY)).toInt(),
			arguments.value(argToString(Argument::ViewportWidth)).toInt(),
			arguments.value(argToString(Argument::ViewportHeight)).toInt()};

		// the screen or window selection refers to the screens of this computer: it must not be applied when
		// sharing the screen of a user (demo server on another computer), which would show some random part of it
		if ((viewport.isNull() || viewport.isEmpty()) && demoServerHost.isEmpty())
		{
			viewport = viewportFromScreenSelection();
		}

		const auto disableUpdates = m_configuration.slowDownThumbnailUpdates();

		for (const auto& computerControlInterface : computerControlInterfaces)
		{
			m_demoServerClients += computerControlInterface;

			if (disableUpdates)
			{
				computerControlInterface->setUpdateMode(ComputerControlInterface::UpdateMode::Disabled);
			}
		}

		sendFeatureMessage(FeatureMessage{featureUid, FeatureCommand::StartDemoClient}
							   .addArgument(Argument::DemoAccessToken, demoAccessToken)
							   .addArgument(Argument::DemoServerHost, demoServerHost)
							   .addArgument(Argument::DemoServerPort, demoServerPort)
							   .addArgument(Argument::Viewport, viewport),
						   computerControlInterfaces);

		return true;
	}

	if (operation == Operation::Stop)
	{
		const auto enableUpdates = m_configuration.slowDownThumbnailUpdates();

		for (const auto& computerControlInterface : computerControlInterfaces)
		{
			m_demoServerClients.removeAll(computerControlInterface);

			if (enableUpdates &&
				computerControlInterface->updateMode() == ComputerControlInterface::UpdateMode::Disabled)
			{
				computerControlInterface->setUpdateMode(ComputerControlInterface::UpdateMode::Monitoring);
			}
		}

		sendFeatureMessage(FeatureMessage{featureUid, FeatureCommand::StopDemoClient}, computerControlInterfaces);

		return true;
	}

	return false;
}


IMPLEMENT_CONFIG_PROXY(DemoConfiguration)
