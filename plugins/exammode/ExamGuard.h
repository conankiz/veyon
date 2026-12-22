// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// 32 bits per pixel (0xffRRGGBB) without padding, empty if the screen could not be captured
struct ExamScreen
{
	int width{0};
	int height{0};
	std::vector<uint32_t> pixels{};
};

// Applications opened during exams, written by the thread of the guard
class ExamViolations
{
public:
	void add(ExamScreen screen)
	{
		const std::lock_guard<std::mutex> lock(m_mutex);
		m_screen = std::move(screen);
		++m_count;
	}

	int count() const
	{
		return m_count;
	}

	// screen at the time of the last violation
	ExamScreen screen() const
	{
		const std::lock_guard<std::mutex> lock(m_mutex);
		return m_screen;
	}

private:
	mutable std::mutex m_mutex;
	std::atomic<int> m_count{0};
	ExamScreen m_screen{};
};

// Keeps the exam browser in front on the desktop of the current session and blocks the keyboard
// shortcuts for leaving it (Windows only, does nothing elsewhere). Kept free of Qt so it can be
// compiled and checked on its own.
class ExamGuard
{
public:
	// the browser is recognized by its profile directory; windows of programs in trustedDirectory
	// (Veyon itself) are left alone; each other application which shows up is added to violations
	ExamGuard(std::wstring profileDirectory, std::wstring trustedDirectory, ExamViolations& violations);
	~ExamGuard();

	ExamGuard(const ExamGuard&) = delete;
	ExamGuard& operator=(const ExamGuard&) = delete;

	bool isBrowserRunning() const
	{
		return m_browserRunning;
	}

	// shown to the student if not negative
	void setRemainingTime(int seconds)
	{
		m_remainingTime = seconds;
	}

	static bool isSupported();
	// empty if not installed for all users
	static std::wstring edgePath();
	static std::wstring chromePath();

	static void closeBrowser(const std::wstring& profileDirectory);

	// makes the taskbar visible again if a guard could not do it, e.g. after a crash
	static void restoreDesktop();

private:
	void run();

	const std::wstring m_profileDirectory;
	const std::wstring m_trustedDirectory;
	ExamViolations& m_violations;
	std::atomic<int> m_remainingTime{-1};
	std::atomic<bool> m_stop{false};
	std::atomic<bool> m_browserRunning{false};
	std::thread m_thread;
};
