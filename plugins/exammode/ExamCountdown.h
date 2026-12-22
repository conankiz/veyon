// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <string>

// Shows the remaining time of an exam above all windows without taking the focus or any clicks.
// Has to be used by a single thread which dispatches messages.
class ExamCountdown
{
public:
	ExamCountdown();
	~ExamCountdown();

	ExamCountdown(const ExamCountdown&) = delete;
	ExamCountdown& operator=(const ExamCountdown&) = delete;

	// hidden if negative
	void update(int seconds);

	static std::wstring text(int seconds);

private:
	static constexpr auto NoticeTime = 5 * 60;
	static constexpr auto WarningTime = 60;

	static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
	void paint(HDC dc, const RECT& rect) const;

	HWND m_window{nullptr};
	HFONT m_font{nullptr};
	int m_seconds{-1};
};
