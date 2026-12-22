// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

#include "ExamPlan.h"
#include "ExamSession.h"

class ExamModeTest : public QObject
{
	Q_OBJECT
private Q_SLOTS:
	void parsesUrls()
	{
		QCOMPARE(ExamPlan::parseUrl(QStringLiteral(" azota.vn/de-thi/abc ")).toString(), QStringLiteral("https://azota.vn/de-thi/abc"));
		QCOMPARE(ExamPlan::parseUrl(QStringLiteral("http://192.168.1.5:8080/exam")).port(), 8080);

		for (const auto& input : {"", "file:///C:/Windows", "javascript:alert(1)", "edge://settings", "--no-sandbox x", "https://", "https://user:pw@example.com"})
		{
			QVERIFY2(ExamPlan::parseUrl(QString::fromLatin1(input)).isValid() == false, input);
		}

		// passed to the browser as unquoted parameter
		const auto encoded = ExamPlan::parseUrl(QStringLiteral("example.com/a b\" --no-sandbox?q=\"x y")).toString(QUrl::FullyEncoded);
		QVERIFY(encoded.contains(QLatin1Char(' ')) == false);
		QVERIFY(encoded.contains(QLatin1Char('"')) == false);
	}

	void restrictsSites_data()
	{
		QTest::addColumn<QString>("url");
		QTest::addColumn<QStringList>("allowlist");

		QTest::newRow("host") << QStringLiteral("https://www.azota.vn/de-thi/abc") << QStringList{QStringLiteral("azota.vn")};
		QTest::newRow("port") << QStringLiteral("http://192.168.1.5:8080/exam") << QStringList{QStringLiteral("192.168.1.5:8080")};
		QTest::newRow("google forms") << QStringLiteral("https://docs.google.com/forms/d/e/x/viewform") << QStringList{QStringLiteral("forms.gle"), QStringLiteral("docs.google.com/forms")};
		QTest::newRow("google forms short") << QStringLiteral("https://forms.gle/x") << QStringList{QStringLiteral("forms.gle"), QStringLiteral("docs.google.com/forms")};
		QTest::newRow("google document") << QStringLiteral("https://docs.google.com/document/d/x/edit") << QStringList{QStringLiteral("docs.google.com/document/d/x/edit")};
	}

	void restrictsSites()
	{
		QFETCH(QString, url);
		QFETCH(QStringList, allowlist);

		ExamPlan plan;
		plan.url = ExamPlan::parseUrl(url);
		QCOMPARE(plan.allowlist(), allowlist);

		plan.allowedSites = QStringList{QStringLiteral("https://example.com/exams/"), QStringLiteral("not a url")};
		plan.signInAllowed = true;
		QVERIFY(plan.allowlist().contains(QStringLiteral("example.com/exams")));
		QVERIFY(plan.allowlist().contains(QStringLiteral("accounts.google.com")));
		QVERIFY(plan.allowlist().contains(QString{}) == false);
		QVERIFY(plan.allowlist().contains(QStringLiteral("*")) == false);
	}

	void validatesDuration()
	{
		ExamPlan plan;
		plan.url = ExamPlan::parseUrl(QStringLiteral("example.com"));
		QVERIFY(plan.isValid());
		plan.duration = 0;
		QVERIFY(plan.isValid() == false);
		plan.duration = ExamPlan::MaximumDuration + 1;
		QVERIFY(plan.isValid() == false);
	}

	void storesPlan()
	{
		ExamPlan plan;
		plan.url = ExamPlan::parseUrl(QStringLiteral("example.com/x?y=z"));
		plan.allowedSites = QStringList{QStringLiteral("a.com"), QStringLiteral("b.com/c")};
		plan.signInAllowed = true;
		plan.useChrome = true;
		plan.closeAtEnd = true;
		plan.duration = 90;

		const auto loaded = ExamPlan::fromJson(plan.toJson());
		QVERIFY(loaded.isSameExam(plan));
		QCOMPARE(loaded.duration, 90);
		QVERIFY(loaded.closeAtEnd);

		// the page has to be opened again in the other browser
		plan.useChrome = false;
		QVERIFY(loaded.isSameExam(plan) == false);
	}

	void restoresPreviousPolicies()
	{
		const QTemporaryDir dir;
		QSettings policies(dir.filePath(QStringLiteral("policies.ini")), QSettings::IniFormat);
		QSettings state(dir.filePath(QStringLiteral("state.ini")), QSettings::IniFormat);

		policies.setValue(QStringLiteral("URLBlocklist/1"), QStringLiteral("facebook.com"));
		policies.setValue(QStringLiteral("HubsSidebarEnabled"), 1);
		policies.setValue(QStringLiteral("HomepageLocation"), QStringLiteral("https://school.vn"));

		QVERIFY(ExamSession::applyPolicies(policies, state, {QStringLiteral("a.com"), QStringLiteral("b.com")}));
		QCOMPARE(policies.value(QStringLiteral("URLBlocklist/1")).toString(), QStringLiteral("*"));
		QCOMPARE(policies.value(QStringLiteral("URLAllowlist/2")).toString(), QStringLiteral("b.com"));

		// another exam or a restart in between must not replace the backup
		QVERIFY(ExamSession::applyPolicies(policies, state, {QStringLiteral("c.com")}));
		QVERIFY(policies.contains(QStringLiteral("URLAllowlist/2")) == false);

		ExamSession::restorePolicies(policies, state);
		QCOMPARE(policies.value(QStringLiteral("URLBlocklist/1")).toString(), QStringLiteral("facebook.com"));
		QCOMPARE(policies.value(QStringLiteral("HubsSidebarEnabled")).toInt(), 1);
		QCOMPARE(policies.value(QStringLiteral("HomepageLocation")).toString(), QStringLiteral("https://school.vn"));
		QVERIFY(policies.contains(QStringLiteral("URLAllowlist/1")) == false);
		QVERIFY(policies.contains(QStringLiteral("DeveloperToolsAvailability")) == false);
		QVERIFY(state.allKeys().isEmpty());

		// nothing to restore: policies set by an administrator stay untouched
		ExamSession::restorePolicies(policies, state);
		QCOMPARE(policies.value(QStringLiteral("URLBlocklist/1")).toString(), QStringLiteral("facebook.com"));
	}

	void limitsRemainingTime()
	{
		const auto now = QDateTime::currentDateTimeUtc();
		QCOMPARE(ExamSession::remainingTime(now, now.addSecs(600), 45), qint64(600));
		QVERIFY(ExamSession::remainingTime(now, now.addSecs(-1), 45) <= 0);
		QCOMPARE(ExamSession::remainingTime(now, now.addYears(5), 45), qint64(45 * 60));
	}
};

QTEST_GUILESS_MAIN(ExamModeTest)

#include "ExamModeTest.moc"
