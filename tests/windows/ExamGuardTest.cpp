// Checks ExamGuard with Microsoft Edge on a real Windows desktop: built and run by the Windows CI workflow.
#include <windows.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>

#include "../../plugins/exammode/ExamGuard.h"

static int failures = 0;

#define CHECK(condition) \
	do { const bool ok = (condition); std::printf("%s line %d: %s\n", ok ? "ok    " : "FAILED", __LINE__, #condition); \
		 if (!ok) { ++failures; } std::fflush(stdout); } while (0)

static bool waitFor(const std::function<bool()>& condition, int seconds)
{
	for (int i = 0; i < seconds * 10; ++i)
	{
		if (condition())
		{
			return true;
		}
		Sleep(100);
	}
	return false;
}

static DWORD start(std::wstring commandLine)
{
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if (CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi) == FALSE)
	{
		return 0;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return pi.dwProcessId;
}

static HWND findNotepad()
{
	return FindWindowW(L"Notepad", nullptr);
}

static std::wstring foregroundTitle()
{
	wchar_t title[256]{};
	GetWindowTextW(GetForegroundWindow(), title, 255);
	return title;
}

static bool isForegroundOf(DWORD processId)
{
	DWORD foregroundProcessId = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &foregroundProcessId);
	return processId != 0 && foregroundProcessId == processId;
}

// a key swallowed by the hook never becomes pressed
static bool canPress(WORD key)
{
	INPUT input{};
	input.type = INPUT_KEYBOARD;
	input.ki.wVk = key;
	SendInput(1, &input, sizeof(input));
	Sleep(100);
	const auto pressed = (GetAsyncKeyState(key) & 0x8000) != 0;
	input.ki.dwFlags = KEYEVENTF_KEYUP;
	SendInput(1, &input, sizeof(input));
	Sleep(100);
	return pressed;
}

int main()
{
	const std::wstring profile = L"C:\\ProgramData\\VeyonExamBrowser-Test";

	start(L"notepad.exe");
	CHECK(waitFor([]() { return findNotepad() && IsIconic(findNotepad()) == FALSE; }, 10));
	CHECK(canPress(VK_F12));

	const auto browser = ExamGuard::browserPath();
	std::printf("browser: %ls\n", browser.c_str());
	CHECK(browser.empty() == false);

	ExamViolations violations;
	auto guard = std::make_unique<ExamGuard>(profile, L"C:\\Veyon", violations);
	CHECK(waitFor([]() { return IsIconic(findNotepad()) != FALSE; }, 5));
	CHECK(guard->isBrowserRunning() == false);
	CHECK(canPress(VK_F12) == false);
	CHECK(canPress(VK_LWIN) == false);
	CHECK(canPress('A'));

	const auto processId = start(L"\"" + browser + L"\" --kiosk https://example.com --edge-kiosk-type=public-browsing "
								 L"--kiosk-idle-timeout-minutes=0 --no-first-run --user-data-dir=" + profile);
	CHECK(waitFor([&]() { return guard->isBrowserRunning(); }, 30));
	CHECK(waitFor([&]() { return isForegroundOf(processId); }, 30));
	Sleep(6000);
	std::printf("foreground: %ls\n", foregroundTitle().c_str());

	CHECK(IsZoomed(GetForegroundWindow()));

	// switching to another application: it stays visible for a screenshot before it is minimized
	CHECK(violations.count() == 0);
	ShowWindow(findNotepad(), SW_RESTORE);
	SetForegroundWindow(findNotepad());
	Sleep(2000);
	CHECK(violations.count() == 1);
	const auto screen = violations.screen();
	std::printf("screen: %dx%d\n", screen.width, screen.height);
	CHECK(screen.width == GetSystemMetrics(SM_CXVIRTUALSCREEN) && screen.height == GetSystemMetrics(SM_CYVIRTUALSCREEN));
	CHECK(screen.pixels.size() == static_cast<size_t>(screen.width) * screen.height);
	CHECK(IsIconic(findNotepad()) == FALSE);
	CHECK(waitFor([&]() { return IsIconic(findNotepad()) && isForegroundOf(processId); }, 8));
	CHECK(violations.count() == 1);
	// the guard looks at the windows every 250 ms and has to see it minimized first
	Sleep(1000);
	ShowWindow(findNotepad(), SW_RESTORE);
	SetForegroundWindow(findNotepad());
	CHECK(waitFor([&]() { return violations.count() == 2; }, 4));
	CHECK(waitFor([]() { return IsIconic(findNotepad()) != FALSE; }, 8));
	Sleep(1000);

	// a window which shows up behind the browser is minimized without being reported
	ShowWindow(findNotepad(), SW_SHOWNOACTIVATE);
	CHECK(isForegroundOf(processId));
	Sleep(500);
	CHECK(waitFor([]() { return IsIconic(findNotepad()) != FALSE; }, 5));
	CHECK(violations.count() == 2);

	ExamGuard::closeBrowser(profile);
	CHECK(waitFor([&]() { return guard->isBrowserRunning() == false; }, 10));

	guard.reset();
	CHECK(canPress(VK_F12));
	ShowWindow(findNotepad(), SW_RESTORE);
	Sleep(1000);
	CHECK(IsIconic(findNotepad()) == FALSE);
	const auto taskbar = FindWindowW(L"Shell_TrayWnd", nullptr);
	std::printf("taskbar: %d\n", taskbar != nullptr);
	CHECK(taskbar == nullptr || IsWindowVisible(taskbar));

	PostMessageW(findNotepad(), WM_CLOSE, 0, 0);

	std::printf("%d failures\n", failures);
	return failures == 0 ? 0 : 1;
}
