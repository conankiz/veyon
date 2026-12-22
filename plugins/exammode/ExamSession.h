// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <memory>

#include "ExamGuard.h"
#include "ExamPlan.h"

class QSettings;

// The exam running on this computer. It is stored in the registry so that it continues after a
// restart and the previous browser policies are restored in any case.
class ExamSession : public QObject
{
	Q_OBJECT
public:
	enum class Error
	{
		None,
		InvalidPlan,
		Unsupported,
		BrowserNotFound,
		PolicyNotWritable
	};
	Q_ENUM(Error)

	explicit ExamSession(QObject* parent = nullptr);
	~ExamSession() override;

	void resume();
	Error start(const ExamPlan& plan);
	// closes the page after the given time in minutes
	void stop(int submissionTime);

	bool isActive() const
	{
		return m_active;
	}

	// number of applications opened during exams since the start of the server
	int violations() const
	{
		return m_violations.count();
	}

	// PNG image of the screen at the time of the last violation, empty if it could not be captured
	QByteArray screenshot();

	static bool applyPolicies(QSettings& policies, QSettings& state, const QStringList& allowlist);
	static void restorePolicies(QSettings& policies, QSettings& state);

	// limits the remaining time to the duration, as the clock may have been set back
	static qint64 remainingTime(const QDateTime& now, const QDateTime& end, int durationMinutes);

private:
	static constexpr auto UpdateInterval = 1000;
	static constexpr auto MaximumScreenshotSize = 4 * 1024 * 1024;
	static constexpr auto BrowserStartTimeout = 10000;

	void setEndTime(const QDateTime& endTime);
	void finish();
	void expire();
	void update();
	void launchBrowser();
	static QString browserPath(bool useChrome);
	static bool applyBrowserPolicies(const QStringList& allowlist);
	static void restoreBrowserPolicies();
	static QString currentUser();
	static QString profileDirectory();

	ExamPlan m_plan{};
	QDateTime m_endTime{};
	bool m_active{false};
	QTimer m_timer;
	QElapsedTimer m_browserStart;
	ExamViolations m_violations;
	QByteArray m_screenshot{};
	int m_screenshotViolation{0};
	std::unique_ptr<ExamGuard> m_guard;
};
