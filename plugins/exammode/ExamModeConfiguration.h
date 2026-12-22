// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "Configuration/Proxy.h"

#define FOREACH_EXAM_MODE_CONFIG_PROPERTY(OP) \
	OP(ExamModeConfiguration, m_configuration, QJsonArray, recentExams, setRecentExams, "RecentExams", "ExamMode", QJsonArray(), Configuration::Property::Flag::Standard)

DECLARE_CONFIG_PROXY(ExamModeConfiguration, FOREACH_EXAM_MODE_CONFIG_PROPERTY)
