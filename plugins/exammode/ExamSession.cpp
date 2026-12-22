// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QBuffer>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QImage>
#include <QJsonDocument>
#include <QMap>
#include <QSettings>

#include "ExamGuard.h"
#include "ExamSession.h"
#include "PlatformCoreFunctions.h"
#include "PlatformSessionFunctions.h"
#include "PlatformUserFunctions.h"

namespace
{

// only administrators can write to these keys
class StateSettings : public QSettings
{
public:
	StateSettings() :
		QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Veyon Exam Mode"), QSettings::NativeFormat)
	{
	}
};

// contains the previous policies only
class ChromeStateSettings : public QSettings
{
public:
	ChromeStateSettings() :
		QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Veyon Exam Mode Chrome"), QSettings::NativeFormat)
	{
	}
};

class EdgePolicySettings : public QSettings
{
public:
	EdgePolicySettings() :
		QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Policies\\Microsoft\\Edge"), QSettings::NativeFormat)
	{
	}
};

class ChromePolicySettings : public QSettings
{
public:
	ChromePolicySettings() :
		QSettings(QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\Policies\\Google\\Chrome"), QSettings::NativeFormat)
	{
	}
};

const auto PlanKey = QStringLiteral("Plan");
const auto EndTimeKey = QStringLiteral("EndTime");
const auto PreviousPoliciesKey = QStringLiteral("PreviousPolicies");
const auto BlocklistKey = QStringLiteral("URLBlocklist");
const auto AllowlistKey = QStringLiteral("URLAllowlist");

// a browser ignores the policies it does not know
const QMap<QString, int> ToolPolicies{
	{QStringLiteral("DeveloperToolsAvailability"), 2},
	// side bar of Edge with Copilot
	{QStringLiteral("HubsSidebarEnabled"), 0},
	// side panels of Chrome with Google Lens, AI Mode and Gemini
	{QStringLiteral("LensOverlaySettings"), 1},
	{QStringLiteral("AIModeSettings"), 1},
	{QStringLiteral("GeminiSettings"), 1},
	{QStringLiteral("SearchContentSharingSettings"), 1},
};

QStringList policyKeys(QSettings& policies)
{
	QStringList keys;
	for (const auto& list : {BlocklistKey, AllowlistKey})
	{
		policies.beginGroup(list);
		const auto entries = policies.childKeys();
		policies.endGroup();
		for (const auto& entry : entries)
		{
			keys << list + QLatin1Char('/') + entry;
		}
	}

	const auto toolPolicies = ToolPolicies.keys();
	for (const auto& key : toolPolicies)
	{
		if (policies.contains(key))
		{
			keys << key;
		}
	}

	return keys;
}

void removePolicies(QSettings& policies)
{
	const auto keys = QStringList{BlocklistKey, AllowlistKey} + ToolPolicies.keys();
	for (const auto& key : keys)
	{
		policies.remove(key);
	}
}

}



ExamSession::ExamSession(QObject* parent) :
	QObject(parent),
	m_timer(this)
{
	connect(&m_timer, &QTimer::timeout, this, &ExamSession::update);
}



ExamSession::~ExamSession() = default;



void ExamSession::resume()
{
	if (ExamGuard::isSupported() == false)
	{
		return;
	}

	StateSettings state;
	if (state.contains(PreviousPoliciesKey) == false)
	{
		return;
	}

	m_plan = ExamPlan::fromJson(QJsonDocument::fromJson(state.value(PlanKey).toString().toUtf8()).object());
	m_endTime = QDateTime::fromString(state.value(EndTimeKey).toString(), Qt::ISODate);

	if (m_plan.isValid() == false || m_endTime.isValid() == false ||
		remainingTime(QDateTime::currentDateTimeUtc(), m_endTime, m_plan.duration) <= 0)
	{
		vInfo() << "cleaning up after an exam which is over";
		expire();
		ExamGuard::restoreDesktop();
		return;
	}

	vInfo() << "resuming exam until" << m_endTime;
	applyBrowserPolicies(m_plan.allowlist());
	m_active = true;
	update();
	m_timer.start(UpdateInterval);
}



ExamSession::Error ExamSession::start(const ExamPlan& plan)
{
	if (plan.isValid() == false)
	{
		return Error::InvalidPlan;
	}

	if (ExamGuard::isSupported() == false)
	{
		return Error::Unsupported;
	}

	if (browserPath(plan.useChrome).isEmpty())
	{
		return Error::BrowserNotFound;
	}

	// only the time changes: keep the page with the answers entered so far
	const auto keepBrowser = m_active && m_plan.isSameExam(plan);

	if (applyBrowserPolicies(plan.allowlist()) == false)
	{
		if (m_active == false)
		{
			restoreBrowserPolicies();
		}
		return Error::PolicyNotWritable;
	}

	m_plan = plan;
	m_active = true;
	setEndTime(QDateTime::currentDateTimeUtc().addSecs(qint64(plan.duration) * 60));

	if (keepBrowser == false)
	{
		ExamGuard::closeBrowser(profileDirectory().toStdWString());
		m_browserStart.invalidate();
	}

	vInfo() << "exam started until" << m_endTime;

	update();
	m_timer.start(UpdateInterval);

	return Error::None;
}



void ExamSession::stop(int submissionTime)
{
	if (submissionTime > 0)
	{
		if (m_active)
		{
			m_plan.duration = qMin(submissionTime, ExamPlan::MaximumSubmissionTime);
			m_plan.closeAtEnd = true;
			setEndTime(QDateTime::currentDateTimeUtc().addSecs(qint64(m_plan.duration) * 60));
			vInfo() << "exam will be closed at" << m_endTime;
			update();
			return;
		}

		if (m_plan.isValid())
		{
			// the time was up before, but the page is still open
			QTimer::singleShot(qMin(submissionTime, ExamPlan::MaximumSubmissionTime) * 60 * 1000, this, [this]() {
				if (m_active == false)
				{
					ExamGuard::closeBrowser(profileDirectory().toStdWString());
				}
			});
			return;
		}
	}

	if (m_active)
	{
		finish();
	}

	ExamGuard::closeBrowser(profileDirectory().toStdWString());
}



bool ExamSession::applyPolicies(QSettings& policies, QSettings& state, const QStringList& allowlist)
{
	// never overwrite the backup with the policies of an exam
	if (state.contains(PreviousPoliciesKey) == false)
	{
		QJsonObject previousPolicies;
		const auto keys = policyKeys(policies);
		for (const auto& key : keys)
		{
			previousPolicies[key] = QJsonValue::fromVariant(policies.value(key));
		}

		state.setValue(PreviousPoliciesKey, QString::fromUtf8(QJsonDocument(previousPolicies).toJson(QJsonDocument::Compact)));
		state.sync();
		if (state.status() != QSettings::NoError)
		{
			return false;
		}
	}

	removePolicies(policies);
	policies.setValue(BlocklistKey + QStringLiteral("/1"), QStringLiteral("*"));
	for (int i = 0; i < allowlist.size(); ++i)
	{
		policies.setValue(QStringLiteral("%1/%2").arg(AllowlistKey).arg(i + 1), allowlist[i]);
	}
	for (auto it = ToolPolicies.constBegin(); it != ToolPolicies.constEnd(); ++it)
	{
		policies.setValue(it.key(), it.value());
	}
	policies.sync();

	return policies.status() == QSettings::NoError;
}



void ExamSession::restorePolicies(QSettings& policies, QSettings& state)
{
	if (state.contains(PreviousPoliciesKey) == false)
	{
		return;
	}

	const auto previousPolicies = QJsonDocument::fromJson(state.value(PreviousPoliciesKey).toString().toUtf8()).object();

	removePolicies(policies);
	for (auto it = previousPolicies.begin(); it != previousPolicies.end(); ++it)
	{
		if (it.value().isString())
		{
			policies.setValue(it.key(), it.value().toString());
		}
		else
		{
			policies.setValue(it.key(), it.value().toInt());
		}
	}
	policies.sync();

	if (policies.status() == QSettings::NoError)
	{
		state.clear();
		state.sync();
	}
}



// both browsers are restricted, as the exam can be started again with the other one
bool ExamSession::applyBrowserPolicies(const QStringList& allowlist)
{
	StateSettings edgeState;
	EdgePolicySettings edgePolicies;
	ChromeStateSettings chromeState;
	ChromePolicySettings chromePolicies;

	return applyPolicies(edgePolicies, edgeState, allowlist) &&
		   applyPolicies(chromePolicies, chromeState, allowlist);
}



void ExamSession::restoreBrowserPolicies()
{
	// resume() looks for the state of Edge, so it has to be removed last
	ChromeStateSettings chromeState;
	ChromePolicySettings chromePolicies;
	restorePolicies(chromePolicies, chromeState);

	StateSettings edgeState;
	EdgePolicySettings edgePolicies;
	restorePolicies(edgePolicies, edgeState);
}



qint64 ExamSession::remainingTime(const QDateTime& now, const QDateTime& end, int durationMinutes)
{
	return qMin(now.secsTo(end), qint64(durationMinutes) * 60);
}



void ExamSession::setEndTime(const QDateTime& endTime)
{
	m_endTime = endTime;

	StateSettings state;
	state.setValue(PlanKey, QString::fromUtf8(QJsonDocument(m_plan.toJson()).toJson(QJsonDocument::Compact)));
	state.setValue(EndTimeKey, m_endTime.toString(Qt::ISODate));
}



QByteArray ExamSession::screenshot()
{
	const auto violation = m_violations.count();
	if (m_screenshotViolation != violation)
	{
		m_screenshotViolation = violation;
		m_screenshot.clear();

		const auto screen = m_violations.screen();
		if (screen.pixels.empty() == false)
		{
			QImage image(reinterpret_cast<const uchar*>(screen.pixels.data()), screen.width, screen.height,
						 screen.width * int(sizeof(uint32_t)), QImage::Format_RGB32);
			do
			{
				QBuffer buffer(&m_screenshot);
				buffer.open(QIODevice::WriteOnly | QIODevice::Truncate);
				image.save(&buffer, "PNG", 50);
				image = image.scaled(image.size() / 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
			}
			while (m_screenshot.size() > MaximumScreenshotSize);
		}
	}

	return m_screenshot;
}



void ExamSession::finish()
{
	m_timer.stop();
	m_active = false;
	m_guard.reset();

	restoreBrowserPolicies();

	vInfo() << "exam finished";
}



void ExamSession::expire()
{
	finish();

	// otherwise the page stays open so that unsent answers are not lost
	if (m_plan.closeAtEnd)
	{
		ExamGuard::closeBrowser(profileDirectory().toStdWString());
	}
}



void ExamSession::update()
{
	const auto now = QDateTime::currentDateTimeUtc();
	const auto remaining = remainingTime(now, m_endTime, m_plan.duration);
	if (remaining <= 0)
	{
		expire();
		return;
	}
	if (remaining < now.secsTo(m_endTime))
	{
		setEndTime(now.addSecs(remaining));
	}

	if (VeyonCore::platform().sessionFunctions().currentSessionHasUser() == false)
	{
		m_guard.reset();
		return;
	}

	if (m_guard == nullptr)
	{
		m_guard = std::make_unique<ExamGuard>(profileDirectory().toStdWString(),
											  QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toStdWString(),
											  m_violations);
	}

	m_guard->setRemainingTime(static_cast<int>(remaining));

	if (m_guard->isBrowserRunning() == false &&
		(m_browserStart.isValid() == false || m_browserStart.hasExpired(BrowserStartTimeout)))
	{
		launchBrowser();
	}
}



void ExamSession::launchBrowser()
{
	m_browserStart.start();

	// the session user can be unknown for a moment after logging on
	const auto user = currentUser();
	if (user.isEmpty())
	{
		return;
	}

	const auto program = browserPath(m_plan.useChrome);
	QStringList parameters{
		QStringLiteral("--kiosk"),
		m_plan.url.toString(QUrl::FullyEncoded),
		QStringLiteral("--no-first-run"),
	};

	if (program == QString::fromStdWString(ExamGuard::chromePath()))
	{
		parameters << QStringLiteral("--incognito")
				   << QStringLiteral("--no-default-browser-check")
				   // still recognized by ExamGuard as it starts with the directory
				   << QStringLiteral("--user-data-dir=") + profileDirectory() + QStringLiteral("-Chrome");
	}
	else
	{
		parameters << QStringLiteral("--edge-kiosk-type=public-browsing")
				   // otherwise the page is reset after 5 minutes without input
				   << QStringLiteral("--kiosk-idle-timeout-minutes=0")
				   << QStringLiteral("--user-data-dir=") + profileDirectory();
	}

	VeyonCore::platform().coreFunctions().runProgramAsUser(program, parameters, user, {});
}



QString ExamSession::browserPath(bool useChrome)
{
	const auto edge = QString::fromStdWString(ExamGuard::edgePath());
	const auto chrome = QString::fromStdWString(ExamGuard::chromePath());

	return (useChrome && chrome.isEmpty() == false) || edge.isEmpty() ? chrome : edge;
}



QString ExamSession::currentUser()
{
	return VeyonCore::platform().userFunctions().queryCurrentUserProperty(PlatformUserFunctions::UserProperty::LoginName);
}



QString ExamSession::profileDirectory()
{
	// parameters are passed unquoted, so the path must not contain spaces; the profile is created
	// by the browser itself and thus belongs to the user
	const auto user = QCryptographicHash::hash(currentUser().toUtf8(), QCryptographicHash::Sha256).toHex().left(16);
	return QStringLiteral("%1\\VeyonExamBrowser-%2").arg(qEnvironmentVariable("ProgramData", QStringLiteral("C:\\ProgramData")),
														 QString::fromLatin1(user));
}
