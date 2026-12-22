// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <atomic>
#include <string>
#include <thread>

// Keeps the exam browser in front on the desktop of the current session and blocks the keyboard
// shortcuts for leaving it (Windows only, does nothing elsewhere). Kept free of Qt so it can be
// compiled and checked on its own.
class ExamGuard
{
public:
	// the browser is recognized by its profile directory; windows of programs in trustedDirectory
	// (Veyon itself) are left alone
	ExamGuard(std::wstring profileDirectory, std::wstring trustedDirectory);
	~ExamGuard();

	ExamGuard(const ExamGuard&) = delete;
	ExamGuard& operator=(const ExamGuard&) = delete;

	bool isBrowserRunning() const
	{
		return m_browserRunning;
	}

	static bool isSupported();
	static std::wstring browserPath();
	static void closeBrowser(const std::wstring& profileDirectory);

	// makes the taskbar visible again if a guard could not do it, e.g. after a crash
	static void restoreDesktop();

private:
	void run();

	const std::wstring m_profileDirectory;
	const std::wstring m_trustedDirectory;
	std::atomic<bool> m_stop{false};
	std::atomic<bool> m_browserRunning{false};
	std::thread m_thread;
};
