// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <array>

#include <QDateTime>
#include <QDir>
#include <QInputDialog>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>

#include "ExamModeConfiguration.h"
#include "ExamModeDialog.h"
#include "ExamModeFeaturePlugin.h"
#include "Filesystem.h"
#include "PlatformFilesystemFunctions.h"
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
		sendFeatureMessage(FeatureMessage{featureUid, FeatureCommand::StopExam}
							   .addArgument(Argument::Duration, arguments.value(argToString(Argument::Duration)).toInt()),
						   computerControlInterfaces);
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
						   .addArgument(Argument::UseChrome, arguments.value(argToString(Argument::UseChrome)).toBool())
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
							   {argToString(Argument::UseChrome), plan.useChrome},
							   {argToString(Argument::Duration), plan.duration}},
							  computerControlInterfaces);
	}

	if (feature == m_stopExamFeature)
	{
		static constexpr std::array<int, 4> SubmissionTimes{0, 1, 2, 5};
		static constexpr auto DefaultChoice = 2;

		QStringList choices;
		for (const auto minutes : SubmissionTimes)
		{
			choices << (minutes == 0 ? tr("Now") : tr("In %1 minutes").arg(minutes));
		}

		auto accepted = false;
		const auto choice = QInputDialog::getItem(master.mainWindow(), tr("End exam"),
												  tr("The exam page will be closed on %1 computers and answers which have not been "
													 "submitted by then will be lost. The students see the remaining time.\n\n"
													 "When do you want to close the page?").arg(computerControlInterfaces.count()),
												  choices, DefaultChoice, false, &accepted);
		if (accepted)
		{
			controlFeature(m_startExamFeature.uid(), Operation::Stop,
						   {{argToString(Argument::Duration), SubmissionTimes.at(choices.indexOf(choice))}},
						   computerControlInterfaces);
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
	{
		const auto imageData = message.argument(Argument::Screenshot).toByteArray();
		vInfo() << "application opened during exam on" << computerControlInterface << "screenshot size:" << imageData.size();
		if (VeyonCore::component() == VeyonCore::Component::Master)
		{
			takeScreenshot(computerControlInterface, imageData);
		}
		return true;
	}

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
		plan.useChrome = message.argument(Argument::UseChrome).toBool();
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
		m_session.stop(message.argument(Argument::Duration).toInt());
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
									   FeatureMessage{m_startExamFeature.uid(), FeatureCommand::ReportViolation}
										   .addArgument(Argument::Screenshot, m_session.screenshot()));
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



void ExamModeFeaturePlugin::takeScreenshot(const ComputerControlInterface::Pointer& computerControlInterface,
										   const QByteArray& imageData)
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

	const auto image = QImage::fromData(imageData, "PNG");
	if (image.isNull() == false)
	{
		saveScreenshot(computerControlInterface, image);
		return;
	}

	// the pointer passed to feature plugins does not keep the interface alive
	auto controlInterface = computerControlInterface.data();
	QTimer::singleShot(ScreenshotDelay, controlInterface, [controlInterface]() {
		if (controlInterface->hasValidFramebuffer())
		{
			Screenshot().take(controlInterface->weakPointer());
		}
	});
}



// like Screenshot::take(), which only supports the framebuffer; that one can be black after Ctrl+Alt+Del
void ExamModeFeaturePlugin::saveScreenshot(const ComputerControlInterface::Pointer& computerControlInterface, QImage image)
{
	auto user = computerControlInterface->userLoginName();
	if (user.isEmpty())
	{
		user = Screenshot::tr("unknown");
	}
	const auto host = computerControlInterface->computer().hostName();
	const auto now = QDateTime::currentDateTime();
	const auto date = now.date().toString(Qt::ISODate);
	const auto time = now.time().toString(Qt::ISODate);

	const auto directory = VeyonCore::filesystem().screenshotDirectoryPath();
	QFile file(directory + QDir::separator() + Screenshot::constructFileName(user, host, now.date(), now.time()));
	if (VeyonCore::filesystem().ensurePathExists(directory) == false ||
		VeyonCore::platform().filesystemFunctions().openFileSafely(&file, QFile::WriteOnly | QFile::Truncate,
																   QFile::ReadOwner | QFile::WriteOwner) == false)
	{
		vCritical() << "could not write" << file.fileName();
		return;
	}

	if (computerControlInterface->userFullName().isEmpty() == false)
	{
		user = QStringLiteral("%1 (%2)").arg(user, computerControlInterface->userFullName());
	}
	const auto caption = QStringLiteral("%1@%2 %3 %4").arg(user, host, date, time);

	static constexpr auto Margin = 14;
	static constexpr auto Padding = 7;

	image = image.convertToFormat(QImage::Format_RGB32);
	QPainter painter(&image);
	auto font = painter.font();
	font.setPointSize(14);
	font.setBold(true);
	painter.setFont(font);
	auto rect = painter.fontMetrics().boundingRect(caption).adjusted(-Padding, -Padding, Padding, Padding);
	rect.moveBottomLeft({Margin, image.height() - Margin});
	painter.fillRect(rect, QColor(255, 255, 255, 160));
	painter.drawText(rect, Qt::AlignCenter, caption);
	painter.end();

	image.setText(Screenshot::metaDataKey(Screenshot::MetaData::User), user);
	image.setText(Screenshot::metaDataKey(Screenshot::MetaData::Host), host);
	image.setText(Screenshot::metaDataKey(Screenshot::MetaData::Date), date);
	image.setText(Screenshot::metaDataKey(Screenshot::MetaData::Time), time);
	image.save(&file, "PNG", 50);
	file.close();

	Q_EMIT VeyonCore::filesystem().screenshotDirectoryModified();
}



QString ExamModeFeaturePlugin::errorMessage(ExamSession::Error error)
{
	switch (error)
	{
	case ExamSession::Error::Unsupported: return tr("only supported on Windows");
	case ExamSession::Error::BrowserNotFound: return tr("neither Microsoft Edge nor Google Chrome is installed");
	case ExamSession::Error::PolicyNotWritable: return tr("no permission to restrict the browser");
	default: break;
	}

	return tr("invalid settings");
}
