// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#ifdef _WIN32

#include "ExamCountdown.h"

namespace
{

constexpr auto ClassName = L"VeyonExamCountdown";
constexpr auto Opacity = 230;
constexpr auto Width = 100;
constexpr auto Height = 32;
constexpr auto FontHeight = 24;
// leaves the window buttons of Edge visible
constexpr auto RightMargin = 150;

}



ExamCountdown::ExamCountdown()
{
	WNDCLASSW windowClass{};
	windowClass.lpfnWndProc = windowProc;
	windowClass.hInstance = GetModuleHandleW(nullptr);
	windowClass.lpszClassName = ClassName;
	RegisterClassW(&windowClass);

	m_window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_LAYERED | WS_EX_TRANSPARENT,
							   ClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, windowClass.hInstance, nullptr);
	if (m_window)
	{
		SetWindowLongPtrW(m_window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
		SetLayeredWindowAttributes(m_window, 0, Opacity, LWA_ALPHA);
	}
}



ExamCountdown::~ExamCountdown()
{
	if (m_window)
	{
		DestroyWindow(m_window);
	}
	if (m_font)
	{
		DeleteObject(m_font);
	}
}



void ExamCountdown::update(int seconds)
{
	if (m_window == nullptr || seconds == m_seconds)
	{
		return;
	}
	m_seconds = seconds;

	if (seconds < 0)
	{
		ShowWindow(m_window, SW_HIDE);
		return;
	}

	const auto screenDc = GetDC(nullptr);
	const auto dpi = GetDeviceCaps(screenDc, LOGPIXELSY);
	ReleaseDC(nullptr, screenDc);
	const auto scaled = [dpi](int size) { return MulDiv(size, dpi, USER_DEFAULT_SCREEN_DPI); };

	if (m_font == nullptr)
	{
		m_font = CreateFontW(-scaled(FontHeight), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
							 CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
	}

	// every second, as the browser can put itself on top or the resolution can change
	SetWindowPos(m_window, HWND_TOPMOST, GetSystemMetrics(SM_CXSCREEN) - scaled(Width + RightMargin), 0,
				 scaled(Width), scaled(Height), SWP_NOACTIVATE | SWP_SHOWWINDOW);
	InvalidateRect(m_window, nullptr, FALSE);
}



std::wstring ExamCountdown::text(int seconds)
{
	const auto twoDigits = [](int number) {
		return (number < 10 ? L"0" : L"") + std::to_wstring(number);
	};

	const auto minutes = seconds / 60;
	const auto time = twoDigits(minutes % 60) + L":" + twoDigits(seconds % 60);
	return minutes < 60 ? time : std::to_wstring(minutes / 60) + L":" + time;
}



LRESULT CALLBACK ExamCountdown::windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
	if (message == WM_PAINT)
	{
		PAINTSTRUCT paintStruct;
		const auto dc = BeginPaint(hwnd, &paintStruct);
		const auto countdown = reinterpret_cast<const ExamCountdown*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
		if (countdown)
		{
			RECT rect{};
			GetClientRect(hwnd, &rect);
			countdown->paint(dc, rect);
		}
		EndPaint(hwnd, &paintStruct);
		return 0;
	}

	return DefWindowProcW(hwnd, message, wParam, lParam);
}



void ExamCountdown::paint(HDC dc, const RECT& rect) const
{
	const auto color = m_seconds <= WarningTime ? RGB(200, 30, 30) :
					   m_seconds <= NoticeTime ? RGB(200, 95, 0) : RGB(50, 50, 50);
	const auto brush = CreateSolidBrush(color);
	FillRect(dc, &rect, brush);
	DeleteObject(brush);

	const auto previousFont = SelectObject(dc, m_font);
	SetBkMode(dc, TRANSPARENT);
	SetTextColor(dc, RGB(255, 255, 255));
	auto textRect = rect;
	DrawTextW(dc, text(m_seconds).c_str(), -1, &textRect, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
	SelectObject(dc, previousFont);
}

#endif
