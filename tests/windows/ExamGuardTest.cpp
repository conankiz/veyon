// Checks ExamGuard with Microsoft Edge or, with the parameter "chrome", Google Chrome on a real Windows desktop: built and run by the Windows CI workflow.
#include <windows.h>

#include <cstdio>
#include <functional>
#include <memory>
#include <string>

#include "../../plugins/exammode/ExamCountdown.h"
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

int main(int argc, char** argv)
{
	const auto useChrome = argc > 1 && std::string(argv[1]) == "chrome";
	const std::wstring profile = L"C:\\ProgramData\\VeyonExamBrowser-Test";

	start(L"notepad.exe");
	CHECK(waitFor([]() { return findNotepad() && IsIconic(findNotepad()) == FALSE; }, 10));
	CHECK(canPress(VK_F12));

	const auto browser = useChrome ? ExamGuard::chromePath() : ExamGuard::edgePath();
	std::printf("browser: %ls\n", browser.c_str());
	CHECK(browser.empty() == false);

	ExamViolations violations;
	auto guard = std::make_unique<ExamGuard>(profile, L"C:\\Veyon", violations);
	CHECK(waitFor([]() { return IsIconic(findNotepad()) != FALSE; }, 5));
	CHECK(guard->isBrowserRunning() == false);
	CHECK(canPress(VK_F12) == false);
	CHECK(canPress(VK_LWIN) == false);
	CHECK(canPress('A'));

	const std::wstring parameters = useChrome ?
		L"--incognito --no-default-browser-check --user-data-dir=" + profile + L"-Chrome" :
		L"--edge-kiosk-type=public-browsing --kiosk-idle-timeout-minutes=0 --user-data-dir=" + profile;
	const auto processId = start(L"\"" + browser + L"\" --kiosk https://example.com --no-first-run " + parameters);
	CHECK(waitFor([&]() { return guard->isBrowserRunning(); }, 30));
	CHECK(waitFor([&]() { return isForegroundOf(processId); }, 30));
	Sleep(6000);
	std::printf("foreground: %ls\n", foregroundTitle().c_str());

	// Chrome covers the whole screen and has no close button
	RECT rect{};
	GetWindowRect(GetForegroundWindow(), &rect);
	std::printf("window: %ld,%ld - %ld,%ld\n", rect.left, rect.top, rect.right, rect.bottom);
	CHECK(useChrome ? rect.left == 0 && rect.top == 0 && rect.right == GetSystemMetrics(SM_CXSCREEN) &&
					  rect.bottom == GetSystemMetrics(SM_CYSCREEN) &&
					  (GetWindowLongPtrW(GetForegroundWindow(), GWL_STYLE) & WS_CAPTION) != WS_CAPTION :
					  IsZoomed(GetForegroundWindow()) != FALSE);

	// the remaining time is shown above the exam page without taking the focus
	CHECK(ExamCountdown::text(59) == L"00:59" && ExamCountdown::text(2700) == L"45:00" && ExamCountdown::text(3661) == L"1:01:01");
	const auto countdown = FindWindowW(L"VeyonExamCountdown", nullptr);
	CHECK(countdown && IsWindowVisible(countdown) == FALSE);
	guard->setRemainingTime(290);
	Sleep(1000);
	CHECK(IsWindowVisible(countdown));
	CHECK(isForegroundOf(processId));
	RECT countdownRect{};
	GetWindowRect(countdown, &countdownRect);
	const auto screenDc = GetDC(nullptr);
	const auto color = GetPixel(screenDc, countdownRect.left + 2, countdownRect.top + 2);
	ReleaseDC(nullptr, screenDc);
	std::printf("countdown: %ld,%ld color %06lx\n", countdownRect.left, countdownRect.top, color);
	CHECK(GetRValue(color) > 150 && GetBValue(color) < 80);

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
	CHECK(FindWindowW(L"VeyonExamCountdown", nullptr) == nullptr);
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
