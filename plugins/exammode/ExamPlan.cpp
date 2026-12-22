// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QJsonArray>

#include "ExamPlan.h"


static QString hostFilter(const QUrl& url)
{
	auto host = url.host(QUrl::FullyEncoded).toLower();
	if (host.startsWith(QLatin1String("www.")))
	{
		host.remove(0, 4);
	}

	return url.port() > 0 ? QStringLiteral("%1:%2").arg(host).arg(url.port()) : host;
}



bool ExamPlan::isValid() const
{
	return parseUrl(url.toString(QUrl::FullyEncoded)).isValid() &&
		   duration >= MinimumDuration && duration <= MaximumDuration;
}



QStringList ExamPlan::allowlist() const
{
	QStringList filters;

	const auto host = hostFilter(url);
	const auto path = url.path(QUrl::FullyEncoded);

	if (host == QLatin1String("forms.gle") ||
		(host == QLatin1String("docs.google.com") && path.startsWith(QLatin1String("/forms"))))
	{
		// not the whole host, otherwise any shared document could be opened
		filters << QStringLiteral("forms.gle") << QStringLiteral("docs.google.com/forms");
	}
	else if (host == QLatin1String("docs.google.com") || host == QLatin1String("sites.google.com") ||
			 host == QLatin1String("drive.google.com"))
	{
		filters << host + path;
	}
	else if (host == QLatin1String("forms.office.com") || host == QLatin1String("forms.cloud.microsoft"))
	{
		filters << QStringLiteral("forms.office.com") << QStringLiteral("forms.cloud.microsoft");
	}
	else
	{
		filters << host;
	}

	for (const auto& site : allowedSites)
	{
		filters << siteFilter(site);
	}

	if (signInAllowed)
	{
		filters << QStringLiteral("accounts.google.com")
				<< QStringLiteral("accounts.google.com.vn")
				<< QStringLiteral("accounts.youtube.com")
				<< QStringLiteral("google.com/recaptcha")
				<< QStringLiteral("login.microsoftonline.com")
				<< QStringLiteral("login.microsoft.com")
				<< QStringLiteral("login.live.com");
	}

	filters.removeAll({});
	filters.removeDuplicates();

	return filters;
}



QJsonObject ExamPlan::toJson() const
{
	return {
		{QStringLiteral("Url"), url.toString(QUrl::FullyEncoded)},
		{QStringLiteral("AllowedSites"), QJsonArray::fromStringList(allowedSites)},
		{QStringLiteral("SignInAllowed"), signInAllowed},
		{QStringLiteral("UseChrome"), useChrome},
		{QStringLiteral("Duration"), duration},
		{QStringLiteral("CloseAtEnd"), closeAtEnd},
	};
}



ExamPlan ExamPlan::fromJson(const QJsonObject& json)
{
	ExamPlan plan;
	plan.url = parseUrl(json[QStringLiteral("Url")].toString());
	plan.signInAllowed = json[QStringLiteral("SignInAllowed")].toBool();
	plan.useChrome = json[QStringLiteral("UseChrome")].toBool();
	plan.duration = json[QStringLiteral("Duration")].toInt();
	plan.closeAtEnd = json[QStringLiteral("CloseAtEnd")].toBool();

	const auto sites = json[QStringLiteral("AllowedSites")].toArray();
	for (const auto& site : sites)
	{
		plan.allowedSites << site.toString();
	}

	return plan;
}



QUrl ExamPlan::parseUrl(const QString& input)
{
	auto text = input.trimmed();
	if (text.isEmpty())
	{
		return {};
	}

	if (text.contains(QLatin1String("://")) == false)
	{
		text.prepend(QLatin1String("https://"));
	}

	const QUrl url(text, QUrl::TolerantMode);
	if (url.isValid() == false || url.host().isEmpty() || url.userInfo().isEmpty() == false ||
		(url.scheme() != QLatin1String("https") && url.scheme() != QLatin1String("http")))
	{
		return {};
	}

	return url;
}



QString ExamPlan::siteFilter(const QString& input)
{
	const auto url = parseUrl(input);
	if (url.isValid() == false)
	{
		return {};
	}

	auto path = url.path(QUrl::FullyEncoded);
	while (path.endsWith(QLatin1Char('/')))
	{
		path.chop(1);
	}

	return hostFilter(url) + path;
}



bool ExamPlan::isSameExam(const ExamPlan& other) const
{
	return url == other.url && allowlist() == other.allowlist() && useChrome == other.useChrome;
}
