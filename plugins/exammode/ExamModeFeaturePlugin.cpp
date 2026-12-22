// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QImage>
#include <QMessageBox>
#include <QPointer>

#include "ExamModeConfiguration.h"
#include "ExamModeDialog.h"
#include "ExamModeFeaturePlugin.h"
#include "Screenshot.h"
#include "VeyonMasterInterface.h"
#include "VeyonServerInterface.h"


IMPLEMENT_CONFIG_PROXY(ExamModeConfiguration)

ExamModeFeaturePlugin::ExamModeFeaturePlugin(QObject* parent) :
	QObject(parent),
	// not modes: locking the screens or showing a demo must not end the exam
	m_startExamFeature(QStringLiteral("ExamMode"),
					   Feature::Flag::Action | Feature::Flag::AllComponents,
					   Feature::Uid("982acbbb-2546-43fd-a8f4-1caf9c891966"),
					   Feature::Uid(),
					   tr("Start exam"), {},
					   tr("Click this button to restrict the computers to the web page of an exam."),
					   QStringLiteral(":/exammode/exam-start.png")),
	m_stopExamFeature(QStringLiteral("StopExamMode"),
					  Feature::Flag::Action | Feature::Flag::Master,
					  Feature::Uid("761020ac-f23d-4c64-b4bd-55dadeb2cd73"),
					  Feature::Uid(),
					  tr("End exam"), {},
					  tr("Click this button to close the exam page and unlock the computers."),
					  QStringLiteral(":/exammode/exam-stop.png")),
	m_features({m_startExamFeature, m_stopExamFeature})
{
	if (VeyonCore::component() == VeyonCore::Component::Server)
	{
		connect(VeyonCore::instance(), &VeyonCore::initialized, &m_session, &ExamSession::resume);
	}
}



bool ExamModeFeaturePlugin::controlFeature(Feature::Uid featureUid, Operation operation, const QVariantMap& arguments,
										   const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (featureUid != m_startExamFeature.uid())
	{
		return false;
	}

	if (operation == Operation::Stop)
	{
		sendFeatureMessage(FeatureMessage{featureUid, FeatureCommand::StopExam}, computerControlInterfaces);
		return true;
	}

	if (operation != Operation::Start)
	{
		return false;
	}

	ExamPlan plan;
	plan.url = ExamPlan::parseUrl(arguments.value(argToString(Argument::WebsiteUrl)).toString());
	plan.duration = arguments.value(argToString(Argument::Duration), ExamPlan::DefaultDuration).toInt();
	if (plan.isValid() == false)
	{
		return false;
	}

	auto examControlInterfaces = computerControlInterfaces;
	if (VeyonCore::component() == VeyonCore::Component::Master)
	{
		// the teacher's computer can be listed as a computer of the room, too
		examControlInterfaces.removeLocalHostInterfaces();
	}

	sendFeatureMessage(FeatureMessage{featureUid, FeatureCommand::StartExam}
						   .addArgument(Argument::WebsiteUrl, plan.url.toString(QUrl::FullyEncoded))
						   .addArgument(Argument::AllowedSites, arguments.value(argToString(Argument::AllowedSites)).toStringList())
						   .addArgument(Argument::SignInAllowed, arguments.value(argToString(Argument::SignInAllowed)).toBool())
						   .addArgument(Argument::Duration, plan.duration),
					   examControlInterfaces);

	return true;
}



bool ExamModeFeaturePlugin::startFeature(VeyonMasterInterface& master, const Feature& feature,
										 const ComputerControlInterfaceList& computerControlInterfaces)
{
	if (feature == m_startExamFeature)
	{
		ExamModeConfiguration config(master.userConfigurationObject());

		ExamModeDialog dialog(config.recentExams(), master.mainWindow());
		if (dialog.exec() != QDialog::Accepted)
		{
			return true;
		}

		config.setRecentExams(dialog.recentExams());
		config.flushStore();

		const auto plan = dialog.plan();
		return controlFeature(feature.uid(), Operation::Start,
							  {{argToString(Argument::WebsiteUrl), plan.url.toString(QUrl::FullyEncoded)},
							   {argToString(Argument::AllowedSites), plan.allowedSites},
							   {argToString(Argument::SignInAllowed), plan.signInAllowed},
							   {argToString(Argument::Duration), plan.duration}},
							  computerControlInterfaces);
	}

	if (feature == m_stopExamFeature)
	{
		if (QMessageBox::question(master.mainWindow(), tr("End exam"),
								  tr("The exam page will be closed on %1 computers and answers which have not been "
									 "submitted will be lost. Do you want to end the exam?").arg(computerControlInterfaces.count()),
								  QMessageBox::Yes | QMessageBox::No, QMessageBox::No) == QMessageBox::Yes)
		{
			controlFeature(m_startExamFeature.uid(), Operation::Stop, {}, computerControlInterfaces);
		}
		return true;
	}

	return false;
}



bool ExamModeFeaturePlugin::stopFeature(VeyonMasterInterface& master, const Feature& feature,
										const ComputerControlInterfaceList& computerControlInterfaces)
{
	Q_UNUSED(master)
	Q_UNUSED(feature)
	Q_UNUSED(computerControlInterfaces)

	// called for all features when switching to another mode such as locking the screens
	return false;
}



bool ExamModeFeaturePlugin::handleFeatureMessage(ComputerControlInterface::Pointer computerControlInterface,
												 const FeatureMessage& message)
{
	if (message.featureUid() != m_startExamFeature.uid())
	{
		return false;
	}

	switch (message.command<FeatureCommand>())
	{
	case FeatureCommand::ReportError:
		showError(computerControlInterface, static_cast<ExamSession::Error>(message.argument(Argument::Error).toInt()));
		return true;

	case FeatureCommand::ReportViolation:
		vInfo() << "application opened during exam on" << computerControlInterface;
		if (VeyonCore::component() == VeyonCore::Component::Master)
		{
			takeScreenshot(computerControlInterface);
		}
		return true;

	default:
		break;
	}

	return false;
}



bool ExamModeFeaturePlugin::handleFeatureMessage(VeyonServerInterface& server,
												 const MessageContext& messageContext,
												 const FeatureMessage& message)
{
	if (message.featureUid() != m_startExamFeature.uid())
	{
		return false;
	}

	switch (message.command<FeatureCommand>())
	{
	case FeatureCommand::StartExam:
	{
		ExamPlan plan;
		plan.url = ExamPlan::parseUrl(message.argument(Argument::WebsiteUrl).toString());
		plan.allowedSites = message.argument(Argument::AllowedSites).toStringList();
		plan.signInAllowed = message.argument(Argument::SignInAllowed).toBool();
		plan.duration = message.argument(Argument::Duration).toInt();

		const auto error = m_session.start(plan);
		if (error != ExamSession::Error::None)
		{
			vWarning() << "could not start exam:" << error;
			server.sendFeatureMessageReply(messageContext,
										   FeatureMessage{message.featureUid(), FeatureCommand::ReportError}
											   .addArgument(Argument::Error, static_cast<int>(error)));
		}
		return true;
	}

	case FeatureCommand::StopExam:
		m_session.stop();
		return true;

	default:
		break;
	}

	return false;
}



void ExamModeFeaturePlugin::sendAsyncFeatureMessages(VeyonServerInterface& server, const MessageContext& messageContext)
{
	static constexpr auto ViolationsProperty = "examModeViolations";

	const auto violations = m_session.violations();
	const auto reportedViolations = messageContext.ioDevice()->property(ViolationsProperty);
	if (reportedViolations.isValid() && reportedViolations.toInt() == violations)
	{
		return;
	}

	messageContext.ioDevice()->setProperty(ViolationsProperty, violations);

	// earlier violations are not reported to new connections
	if (reportedViolations.isValid())
	{
		server.sendFeatureMessageReply(messageContext,
									   FeatureMessage{m_startExamFeature.uid(), FeatureCommand::ReportViolation});
	}
}



bool ExamModeFeaturePlugin::isFeatureActive(VeyonServerInterface& server, Feature::Uid featureUid) const
{
	Q_UNUSED(server)

	return featureUid == m_startExamFeature.uid() && m_session.isActive();
}



void ExamModeFeaturePlugin::showError(const ComputerControlInterface::Pointer& computerControlInterface, ExamSession::Error error)
{
	const auto text = errorMessage(error);
	vWarning() << computerControlInterface << text;

	if (VeyonCore::component() != VeyonCore::Component::Master)
	{
		return;
	}

	// one window for all computers
	static QPointer<QMessageBox> messageBox;
	if (messageBox.isNull())
	{
		messageBox = new QMessageBox(QMessageBox::Warning, tr("Start exam"),
									 tr("The exam could not be started on these computers:"), QMessageBox::Ok);
		messageBox->setAttribute(Qt::WA_DeleteOnClose);
		messageBox->setModal(false);
		messageBox->show();
	}
	messageBox->setInformativeText(messageBox->informativeText() +
								   QStringLiteral("%1: %2\n").arg(computerControlInterface->computerName(), text));
}



void ExamModeFeaturePlugin::takeScreenshot(const ComputerControlInterface::Pointer& computerControlInterface)
{
	// the master has another connection to its own computer which is not shown
	if (computerControlInterface->updateMode() == ComputerControlInterface::UpdateMode::Disabled)
	{
		return;
	}

	auto& lastScreenshot = m_lastScreenshots[computerControlInterface->computer().networkObjectUid()];
	if (lastScreenshot.isValid() && lastScreenshot.hasExpired(MinimumScreenshotInterval) == false)
	{
		return;
	}
	lastScreenshot.start();

	// the pointer passed to feature plugins does not keep the interface alive
	auto controlInterface = computerControlInterface.data();
	QTimer::singleShot(ScreenshotDelay, controlInterface, [controlInterface]() {
		takeScreenshotOfContents(controlInterface, QDeadlineTimer(ScreenshotTimeout));
	});
}



void ExamModeFeaturePlugin::takeScreenshotOfContents(ComputerControlInterface* computerControlInterface, QDeadlineTimer deadline)
{
	const auto valid = computerControlInterface->hasValidFramebuffer();

	if (deadline.hasExpired() == false && (valid == false || isBlack(computerControlInterface->framebuffer())))
	{
		vDebug() << "waiting for screen contents," << deadline.remainingTime() << "ms left";
		QTimer::singleShot(ScreenshotRetryInterval, computerControlInterface, [computerControlInterface, deadline]() {
			takeScreenshotOfContents(computerControlInterface, deadline);
		});
		return;
	}

	if (valid)
	{
		Screenshot().take(computerControlInterface->weakPointer());
	}
}



bool ExamModeFeaturePlugin::isBlack(const QImage& image)
{
	static constexpr auto Step = 16;

	auto black = 0;
	auto total = 0;
	for (int y = 0; y < image.height(); y += Step)
	{
		for (int x = 0; x < image.width(); x += Step)
		{
			black += (image.pixel(x, y) & RGB_MASK) == 0 ? 1 : 0;
			++total;
		}
	}

	return black * 2 >= total;
}



QString ExamModeFeaturePlugin::errorMessage(ExamSession::Error error)
{
	switch (error)
	{
	case ExamSession::Error::Unsupported: return tr("only supported on Windows");
	case ExamSession::Error::BrowserNotFound: return tr("Microsoft Edge is not installed");
	case ExamSession::Error::PolicyNotWritable: return tr("no permission to restrict the browser");
	default: break;
	}

	return tr("invalid settings");
}
