// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QHash>

#include "ExamSession.h"
#include "FeatureProviderInterface.h"

class ExamModeFeaturePlugin : public QObject, FeatureProviderInterface, PluginInterface
{
	Q_OBJECT
	Q_PLUGIN_METADATA(IID "io.veyon.Veyon.Plugins.ExamMode")
	Q_INTERFACES(PluginInterface FeatureProviderInterface)
public:
	enum class Argument
	{
		WebsiteUrl,
		AllowedSites,
		SignInAllowed,
		Duration,
		Error
	};
	Q_ENUM(Argument)

	explicit ExamModeFeaturePlugin(QObject* parent = nullptr);
	~ExamModeFeaturePlugin() override = default;

	Plugin::Uid uid() const override
	{
		return Plugin::Uid{QStringLiteral("26442bd9-8234-4ca0-b0aa-0c6027d6d74b")};
	}

	QVersionNumber version() const override
	{
		return QVersionNumber(1, 0);
	}

	QString name() const override
	{
		return QStringLiteral("ExamMode");
	}

	QString description() const override
	{
		return tr("Restrict computers to the web page of an exam");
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

	bool stopFeature(VeyonMasterInterface& master, const Feature& feature,
					 const ComputerControlInterfaceList& computerControlInterfaces) override;

	bool handleFeatureMessage(ComputerControlInterface::Pointer computerControlInterface,
							  const FeatureMessage& message) override;

	bool handleFeatureMessage(VeyonServerInterface& server,
							  const MessageContext& messageContext,
							  const FeatureMessage& message) override;

	void sendAsyncFeatureMessages(VeyonServerInterface& server, const MessageContext& messageContext) override;

	bool isFeatureActive(VeyonServerInterface& server, Feature::Uid featureUid) const override;

private:
	enum class FeatureCommand
	{
		StartExam,
		StopExam,
		ReportError,
		ReportViolation
	};

	// time until the application is visible in the framebuffer of the master
	static constexpr auto ScreenshotDelay = 1000;
	static constexpr auto MinimumScreenshotInterval = 5000;

	// after Ctrl+Alt+Del the server sends a black screen until it captures the desktop again
	static constexpr auto ScreenshotRetryInterval = 200;
	static constexpr auto ScreenshotTimeout = 5000;

	void showError(const ComputerControlInterface::Pointer& computerControlInterface, ExamSession::Error error);
	void takeScreenshot(const ComputerControlInterface::Pointer& computerControlInterface);
	static void takeScreenshotOfContents(ComputerControlInterface* computerControlInterface, QDeadlineTimer deadline);
	static bool isBlack(const QImage& image);

	static QString errorMessage(ExamSession::Error error);

	const Feature m_startExamFeature;
	const Feature m_stopExamFeature;
	const FeatureList m_features;

	ExamSession m_session;
	QHash<QUuid, QElapsedTimer> m_lastScreenshots;
};
