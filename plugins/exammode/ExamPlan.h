// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QJsonObject>
#include <QStringList>
#include <QUrl>

struct ExamPlan
{
	static constexpr auto MinimumDuration = 1;
	static constexpr auto MaximumDuration = 8 * 60;
	static constexpr auto DefaultDuration = 45;
	static constexpr auto MaximumSubmissionTime = 60;

	QUrl url{};
	QStringList allowedSites{};
	bool signInAllowed{false};
	// Edge is used on computers without Chrome
	bool useChrome{false};
	int duration{DefaultDuration};
	// set when the teacher ends the exam but leaves some time for submitting the answers
	bool closeAtEnd{false};

	bool isValid() const;

	// filters for the URLAllowlist policy of Edge and Chrome
	QStringList allowlist() const;

	QJsonObject toJson() const;
	static ExamPlan fromJson(const QJsonObject& json);

	// http(s) URL or an invalid URL; https is assumed if no scheme is given
	static QUrl parseUrl(const QString& input);

	// host[:port][/path] or an empty string
	static QString siteFilter(const QString& input);

	bool isSameExam(const ExamPlan& other) const;
};
