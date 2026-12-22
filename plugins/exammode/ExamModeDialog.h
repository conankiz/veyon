// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <QDialog>
#include <QJsonArray>

#include "ExamPlan.h"

class QCheckBox;
class QComboBox;
class QDialogButtonBox;
class QPlainTextEdit;
class QSpinBox;

class ExamModeDialog : public QDialog
{
	Q_OBJECT
public:
	explicit ExamModeDialog(const QJsonArray& recentExams, QWidget* parent = nullptr);
	~ExamModeDialog() override = default;

	ExamPlan plan() const;

	// the given exams with the entered one at the top
	QJsonArray recentExams() const;

private:
	static constexpr auto MaximumRecentExams = 20;

	void loadExam(int index);
	void selectBrowser(bool useChrome);
	void validate();

	const QJsonArray m_recentExams;

	QComboBox* m_url;
	QPlainTextEdit* m_allowedSites;
	QCheckBox* m_signInAllowed;
	QComboBox* m_browser;
	QSpinBox* m_duration;
	QDialogButtonBox* m_buttonBox;
};
