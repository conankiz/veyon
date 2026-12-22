// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include "ExamModeDialog.h"


ExamModeDialog::ExamModeDialog(const QJsonArray& recentExams, QWidget* parent) :
	QDialog(parent),
	m_recentExams(recentExams),
	m_url(new QComboBox(this)),
	m_allowedSites(new QPlainTextEdit(this)),
	m_signInAllowed(new QCheckBox(tr("Allow signing in with Google or Microsoft"), this)),
	m_browser(new QComboBox(this)),
	m_duration(new QSpinBox(this)),
	m_buttonBox(new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this))
{
	setWindowTitle(tr("Start exam"));
	setMinimumWidth(520);

	m_url->setEditable(true);
	m_url->setInsertPolicy(QComboBox::NoInsert);
	m_url->completer()->setCompletionMode(QCompleter::PopupCompletion);
	for (const auto& exam : m_recentExams)
	{
		m_url->addItem(exam.toObject()[QStringLiteral("Url")].toString());
	}
	m_url->setCurrentIndex(-1);
	m_url->lineEdit()->setPlaceholderText(QStringLiteral("https://..."));

	m_allowedSites->setPlaceholderText(tr("One website per line, e.g. example.com or example.com/exams"));
	m_allowedSites->setTabChangesFocus(true);
	m_allowedSites->setMaximumHeight(90);

	m_browser->addItem(tr("Microsoft Edge"), false);
	m_browser->addItem(tr("Google Chrome (Microsoft Edge if not installed)"), true);
	selectBrowser(ExamPlan::fromJson(m_recentExams.first().toObject()).useChrome);

	m_duration->setRange(ExamPlan::MinimumDuration, ExamPlan::MaximumDuration);
	m_duration->setValue(ExamPlan::DefaultDuration);
	m_duration->setSuffix(tr(" minutes"));

	m_buttonBox->button(QDialogButtonBox::Ok)->setText(tr("Start exam"));

	auto hint = new QLabel(tr("The computers are unlocked when you end the exam or when the time is up, "
							  "even without a connection to this computer."), this);
	hint->setWordWrap(true);

	auto form = new QFormLayout;
	form->addRow(tr("Exam page"), m_url);
	form->addRow(tr("Other allowed websites"), m_allowedSites);
	form->addRow({}, m_signInAllowed);
	form->addRow(tr("Browser"), m_browser);
	form->addRow(tr("Duration"), m_duration);

	auto layout = new QVBoxLayout(this);
	layout->addLayout(form);
	layout->addWidget(hint);
	layout->addWidget(m_buttonBox);

	connect(m_url, QOverload<int>::of(&QComboBox::activated), this, &ExamModeDialog::loadExam);
	connect(m_url, &QComboBox::editTextChanged, this, &ExamModeDialog::validate);
	connect(m_allowedSites, &QPlainTextEdit::textChanged, this, &ExamModeDialog::validate);
	connect(m_buttonBox, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(m_buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);

	validate();
	m_url->setFocus();
}



ExamPlan ExamModeDialog::plan() const
{
	ExamPlan plan;
	plan.url = ExamPlan::parseUrl(m_url->currentText());
	plan.signInAllowed = m_signInAllowed->isChecked();
	plan.useChrome = m_browser->currentData().toBool();
	plan.duration = m_duration->value();

	const auto lines = m_allowedSites->toPlainText().split(QLatin1Char('\n'));
	for (const auto& line : lines)
	{
		if (line.trimmed().isEmpty() == false)
		{
			plan.allowedSites << line.trimmed();
		}
	}

	return plan;
}



QJsonArray ExamModeDialog::recentExams() const
{
	const auto current = plan().toJson();

	QJsonArray exams{current};
	for (const auto& exam : m_recentExams)
	{
		if (exams.size() < MaximumRecentExams &&
			exam.toObject()[QStringLiteral("Url")] != current[QStringLiteral("Url")])
		{
			exams.append(exam);
		}
	}

	return exams;
}



void ExamModeDialog::loadExam(int index)
{
	const auto exam = ExamPlan::fromJson(m_recentExams.at(index).toObject());

	m_allowedSites->setPlainText(exam.allowedSites.join(QLatin1Char('\n')));
	m_signInAllowed->setChecked(exam.signInAllowed);
	selectBrowser(exam.useChrome);
	m_duration->setValue(exam.duration);
}



void ExamModeDialog::selectBrowser(bool useChrome)
{
	m_browser->setCurrentIndex(m_browser->findData(useChrome));
}



void ExamModeDialog::validate()
{
	const auto exam = plan();

	auto valid = exam.isValid();
	for (const auto& site : exam.allowedSites)
	{
		valid = valid && ExamPlan::siteFilter(site).isEmpty() == false;
	}

	m_buttonBox->button(QDialogButtonBox::Ok)->setEnabled(valid);
}
