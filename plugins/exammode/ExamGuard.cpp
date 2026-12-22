// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ExamGuard.h"

#include <utility>

#ifdef _WIN32

#include "ExamCountdown.h"

#include <windows.h>
#include <dwmapi.h>
#include <tlhelp32.h>
#include <winternl.h>

#include <iterator>
#include <map>

namespace
{

constexpr auto EnforceInterval = 250;
constexpr auto ProcessCacheLifetime = 2000;
// applications which have been open before are no violation
constexpr auto StartupTime = 5000;
constexpr auto MinimizeDelay = 3000;
// time until the application has painted its window
constexpr auto CaptureDelay = 1000;
// after Ctrl+Alt+Del the desktop can't be captured for a moment
constexpr auto CaptureTimeout = 10000;
// a new window may take a moment to become the active one; those opened in the background are no violation
constexpr auto ActivationTime = 1000;
constexpr auto EdgeFileName = L"msedge.exe";
constexpr auto ChromeFileName = L"chrome.exe";

class Handle
{
public:
	explicit Handle(HANDLE handle) : m_handle(handle == INVALID_HANDLE_VALUE ? nullptr : handle) {}
	~Handle()
	{
		if (m_handle)
		{
			CloseHandle(m_handle);
		}
	}
	Handle(const Handle&) = delete;
	Handle& operator=(const Handle&) = delete;

	HANDLE get() const { return m_handle; }

private:
	HANDLE m_handle;
};

std::wstring toLower(std::wstring text)
{
	CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
	return text;
}

std::wstring processPath(DWORD processId)
{
	const Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
	wchar_t path[MAX_PATH * 2]{};
	DWORD size = MAX_PATH * 2;
	if (process.get() == nullptr || QueryFullProcessImageNameW(process.get(), 0, path, &size) == FALSE)
	{
		return {};
	}
	return toLower(path);
}

std::wstring processCommandLine(DWORD processId)
{
	using QueryFunction = NTSTATUS (NTAPI *)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);
	static const auto query = reinterpret_cast<QueryFunction>(reinterpret_cast<void*>(
		GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
	constexpr auto ProcessCommandLineInformation = static_cast<PROCESSINFOCLASS>(60);

	const Handle process(OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId));
	if (process.get() == nullptr || query == nullptr)
	{
		return {};
	}

	ULONG size = 0;
	query(process.get(), ProcessCommandLineInformation, nullptr, 0, &size);
	if (size < sizeof(UNICODE_STRING))
	{
		return {};
	}
	std::vector<ULONG_PTR> buffer(size / sizeof(ULONG_PTR) + 1);
	if (query(process.get(), ProcessCommandLineInformation, buffer.data(), size, &size) < 0)
	{
		return {};
	}
	const auto commandLine = reinterpret_cast<const UNICODE_STRING*>(buffer.data());
	return toLower(std::wstring(commandLine->Buffer, commandLine->Length / sizeof(wchar_t)));
}

// the main process of the browser owns all of its windows
bool isExamBrowser(DWORD processId, const std::wstring& profileDirectory)
{
	const auto commandLine = processCommandLine(processId);
	return commandLine.find(profileDirectory) != std::wstring::npos &&
		   commandLine.find(L"--type=") == std::wstring::npos;
}

std::vector<DWORD> examBrowserProcesses(const std::wstring& profileDirectory)
{
	std::vector<DWORD> processes;
	const Handle snapshot(CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0));
	PROCESSENTRY32W entry{};
	entry.dwSize = sizeof(entry);
	for (auto valid = snapshot.get() && Process32FirstW(snapshot.get(), &entry); valid;
		 valid = Process32NextW(snapshot.get(), &entry))
	{
		if ((lstrcmpiW(entry.szExeFile, EdgeFileName) == 0 || lstrcmpiW(entry.szExeFile, ChromeFileName) == 0) &&
			isExamBrowser(entry.th32ProcessID, profileDirectory))
		{
			processes.push_back(entry.th32ProcessID);
		}
	}
	return processes;
}

std::wstring installedProgram(const std::wstring& relativePath)
{
	for (const auto variable : {L"ProgramFiles(x86)", L"ProgramFiles"})
	{
		wchar_t directory[MAX_PATH]{};
		if (GetEnvironmentVariableW(variable, directory, MAX_PATH) > 0)
		{
			const auto path = std::wstring(directory) + relativePath;
			if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES)
			{
				return path;
			}
		}
	}
	return {};
}

bool isKeyDown(int key)
{
	return (GetAsyncKeyState(key) & 0x8000) != 0;
}

bool isBlockedKey(DWORD key, bool alt, bool ctrl, bool shift)
{
	switch (key)
	{
	case VK_LWIN:
	case VK_RWIN:
	case VK_F11:
	case VK_F12:
		return true;
	case VK_TAB:
	case VK_SPACE:
	case VK_F4:
		return alt;
	case VK_ESCAPE:
		return alt || ctrl;
	case 'N':
	case 'O':
	case 'W':
		return ctrl;
	case 'I':
	case 'J':
	case 'C':
		return ctrl && shift;
	default:
		return false;
	}
}

LRESULT CALLBACK keyboardHook(int code, WPARAM wParam, LPARAM lParam)
{
	if (code == HC_ACTION)
	{
		const auto info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
		if (isBlockedKey(info->vkCode, (info->flags & LLKHF_ALTDOWN) != 0, isKeyDown(VK_CONTROL), isKeyDown(VK_SHIFT)))
		{
			return 1;
		}
	}
	return CallNextHookEx(nullptr, code, wParam, lParam);
}

bool isShellWindow(HWND hwnd)
{
	wchar_t className[64]{};
	GetClassNameW(hwnd, className, 63);
	for (const auto shellClass : {L"Progman", L"WorkerW", L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
	{
		if (lstrcmpW(className, shellClass) == 0)
		{
			return true;
		}
	}
	return false;
}

bool isApplicationWindow(HWND hwnd)
{
	DWORD cloaked = 0;
	if (IsWindowVisible(hwnd) == FALSE || IsIconic(hwnd) || GetWindowTextLengthW(hwnd) == 0 ||
		(SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0))
	{
		return false;
	}

	const auto exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
	return (exStyle & WS_EX_APPWINDOW) ||
		   ((exStyle & WS_EX_TOOLWINDOW) == 0 && GetWindow(hwnd, GW_OWNER) == nullptr);
}

// not in full screen mode, which web pages can request; there the window has no title bar
bool canBeMaximized(HWND hwnd)
{
	const auto style = GetWindowLongPtrW(hwnd, GWL_STYLE);
	return IsZoomed(hwnd) == FALSE && IsIconic(hwnd) == FALSE &&
		   (style & WS_CAPTION) == WS_CAPTION && (style & WS_MAXIMIZEBOX) != 0;
}

bool isBlack(const ExamScreen& screen)
{
	constexpr auto Step = 97;
	size_t black = 0;
	size_t total = 0;
	for (size_t i = 0; i < screen.pixels.size(); i += Step)
	{
		black += (screen.pixels[i] & 0xffffff) == 0 ? 1 : 0;
		++total;
	}
	return black * 20 >= total * 19;
}

ExamScreen captureScreen()
{
	ExamScreen screen;
	const auto width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
	const auto height = GetSystemMetrics(SM_CYVIRTUALSCREEN);

	BITMAPINFO info{};
	info.bmiHeader.biSize = sizeof(info.bmiHeader);
	info.bmiHeader.biWidth = width;
	info.bmiHeader.biHeight = -height; // top-down
	info.bmiHeader.biPlanes = 1;
	info.bmiHeader.biBitCount = 32;
	info.bmiHeader.biCompression = BI_RGB;

	const auto screenDc = GetDC(nullptr);
	const auto memoryDc = CreateCompatibleDC(screenDc);
	void* bits = nullptr;
	const auto bitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
	if (memoryDc && bitmap && bits)
	{
		const auto previousBitmap = SelectObject(memoryDc, bitmap);
		if (BitBlt(memoryDc, 0, 0, width, height, screenDc, GetSystemMetrics(SM_XVIRTUALSCREEN),
				   GetSystemMetrics(SM_YVIRTUALSCREEN), SRCCOPY | CAPTUREBLT))
		{
			GdiFlush();
			const auto pixels = static_cast<const uint32_t*>(bits);
			screen.width = width;
			screen.height = height;
			screen.pixels.assign(pixels, pixels + static_cast<size_t>(width) * height);
		}
		SelectObject(memoryDc, previousBitmap);
	}
	if (bitmap)
	{
		DeleteObject(bitmap);
	}
	if (memoryDc)
	{
		DeleteDC(memoryDc);
	}
	if (screenDc)
	{
		ReleaseDC(nullptr, screenDc);
	}
	return screen;
}

void setTaskbarVisible(bool visible)
{
	for (const auto taskbarClass : {L"Shell_TrayWnd", L"Shell_SecondaryTrayWnd"})
	{
		HWND taskbar = nullptr;
		while ((taskbar = FindWindowExW(nullptr, taskbar, taskbarClass, nullptr)) != nullptr)
		{
			if ((IsWindowVisible(taskbar) != FALSE) != visible)
			{
				ShowWindowAsync(taskbar, visible ? SW_SHOWNA : SW_HIDE);
			}
		}
	}
}

void activate(HWND hwnd)
{
	if (SetForegroundWindow(hwnd) == FALSE || GetForegroundWindow() != hwnd)
	{
		// Windows only lets the process which received the last input change the foreground window
		INPUT input[2]{};
		input[0].type = input[1].type = INPUT_KEYBOARD;
		input[0].ki.wVk = input[1].ki.wVk = 0xE8; // unassigned
		input[1].ki.dwFlags = KEYEVENTF_KEYUP;
		SendInput(2, input, sizeof(INPUT));
		SetForegroundWindow(hwnd);
	}
}

// the server may have been started on another desktop
class DefaultDesktop
{
public:
	DefaultDesktop() :
		m_desktop(OpenDesktopW(L"Default", 0, FALSE, MAXIMUM_ALLOWED))
	{
		if (m_desktop)
		{
			SetThreadDesktop(m_desktop);
		}
	}
	~DefaultDesktop()
	{
		if (m_desktop)
		{
			CloseDesktop(m_desktop);
		}
	}
	DefaultDesktop(const DefaultDesktop&) = delete;
	DefaultDesktop& operator=(const DefaultDesktop&) = delete;

private:
	HDESK m_desktop;
};

class Enforcer
{
public:
	Enforcer(const std::wstring& profileDirectory, const std::wstring& trustedDirectory, ExamViolations& violations) :
		m_profileDirectory(profileDirectory),
		m_trustedDirectory(trustedDirectory),
		m_violations(violations)
	{
	}

	bool enforce()
	{
		const auto now = GetTickCount64();
		if (m_cacheTime == 0 || now - m_cacheTime > ProcessCacheLifetime)
		{
			m_cacheTime = now;
			m_processes.clear();
			m_browserProcesses = examBrowserProcesses(m_profileDirectory);
		}

		setTaskbarVisible(false);

		m_browserWindow = nullptr;
		m_now = now;
		m_foreground = GetForegroundWindow();
		EnumWindows([](HWND hwnd, LPARAM self) -> BOOL {
			reinterpret_cast<Enforcer*>(self)->visit(hwnd);
			return TRUE;
		}, reinterpret_cast<LPARAM>(this));

		// a window which is minimized or closed and shows up again is another violation
		for (auto it = m_intruders.begin(); it != m_intruders.end();)
		{
			if (isApplicationWindow(it->first))
			{
				++it;
				continue;
			}
			if (it->second.isReportPending())
			{
				m_violations.add(captureScreen());
			}
			it = m_intruders.erase(it);
		}

		if (m_browserWindow && canBeMaximized(m_browserWindow))
		{
			ShowWindowAsync(m_browserWindow, SW_MAXIMIZE);
		}

		const auto foreground = m_foreground;
		const auto intruder = m_intruders.find(foreground);
		if (intruder != m_intruders.end() && intruder->second.mayStay(now))
		{
			return m_browserProcesses.empty() == false;
		}

		const auto foregroundType = foreground ? type(foreground) : Type::Other;
		if (foregroundType == Type::Other)
		{
			if (foreground && isShellWindow(foreground) == false)
			{
				ShowWindowAsync(foreground, SW_MINIMIZE);
			}
			if (m_browserWindow)
			{
				if (IsIconic(m_browserWindow))
				{
					ShowWindowAsync(m_browserWindow, SW_RESTORE);
				}
				activate(m_browserWindow);
			}
		}

		return m_browserProcesses.empty() == false;
	}

private:
	enum class Type
	{
		Browser,
		Trusted,
		Other
	};

	Type type(HWND hwnd)
	{
		DWORD processId = 0;
		GetWindowThreadProcessId(hwnd, &processId);
		const auto it = m_processes.find(processId);
		if (it != m_processes.end())
		{
			return it->second;
		}

		auto type = Type::Other;
		if (processId == GetCurrentProcessId() ||
			processPath(processId).compare(0, m_trustedDirectory.size(), m_trustedDirectory) == 0)
		{
			type = Type::Trusted;
		}
		else if (isExamBrowser(processId, m_profileDirectory))
		{
			type = Type::Browser;
		}
		m_processes[processId] = type;
		return type;
	}

	void visit(HWND hwnd)
	{
		const auto minimized = IsIconic(hwnd) != FALSE;
		if ((minimized == false && isApplicationWindow(hwnd) == false) || isShellWindow(hwnd))
		{
			return;
		}

		const auto windowType = type(hwnd);
		if (windowType == Type::Browser)
		{
			if (m_browserWindow == nullptr && IsWindowVisible(hwnd))
			{
				m_browserWindow = hwnd;
			}
		}
		else if (windowType == Type::Other && minimized == false)
		{
			visitIntruder(hwnd);
		}
	}

	void visitIntruder(HWND hwnd)
	{
		if (m_now - m_startTime <= StartupTime)
		{
			ShowWindowAsync(hwnd, SW_MINIMIZE);
			return;
		}

		auto& intruder = m_intruders.emplace(hwnd, Intruder{m_now, 0, 0, false}).first->second;
		if (intruder.minimizeTime == 0)
		{
			if (hwnd == m_foreground || GetWindow(m_foreground, GW_OWNER) == hwnd ||
				(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOPMOST))
			{
				intruder.activeSince = m_now;
				intruder.minimizeTime = m_now + MinimizeDelay;
			}
			else if (m_now - intruder.firstSeen >= ActivationTime)
			{
				intruder.minimizeTime = m_now;
			}
		}

		if (intruder.isReportPending() && m_now - intruder.activeSince >= CaptureDelay)
		{
			auto screen = captureScreen();
			if (isBlack(screen) == false || m_now - intruder.activeSince >= CaptureTimeout)
			{
				m_violations.add(std::move(screen));
				intruder.reported = true;
			}
		}

		if (intruder.mayStay(m_now) == false)
		{
			ShowWindowAsync(hwnd, SW_MINIMIZE);
		}
	}

	struct Intruder
	{
		ULONGLONG firstSeen;
		ULONGLONG activeSince;
		ULONGLONG minimizeTime;
		bool reported;

		bool isReportPending() const
		{
			return activeSince != 0 && reported == false;
		}

		bool mayStay(ULONGLONG now) const
		{
			return minimizeTime == 0 || now < minimizeTime || isReportPending();
		}
	};

	const std::wstring& m_profileDirectory;
	const std::wstring& m_trustedDirectory;
	ExamViolations& m_violations;
	const ULONGLONG m_startTime{GetTickCount64()};
	ULONGLONG m_now{0};
	HWND m_foreground{nullptr};
	std::map<HWND, Intruder> m_intruders;
	std::map<DWORD, Type> m_processes;
	std::vector<DWORD> m_browserProcesses;
	ULONGLONG m_cacheTime{0};
	HWND m_browserWindow{nullptr};
};

}



ExamGuard::ExamGuard(std::wstring profileDirectory, std::wstring trustedDirectory, ExamViolations& violations) :
	m_profileDirectory(toLower(std::move(profileDirectory))),
	m_trustedDirectory(toLower(std::move(trustedDirectory)) + L"\\"),
	m_violations(violations),
	m_thread(&ExamGuard::run, this)
{
}



ExamGuard::~ExamGuard()
{
	m_stop = true;
	m_thread.join();
}



bool ExamGuard::isSupported()
{
	return true;
}



std::wstring ExamGuard::edgePath()
{
	return installedProgram(std::wstring(L"\\Microsoft\\Edge\\Application\\") + EdgeFileName);
}



std::wstring ExamGuard::chromePath()
{
	return installedProgram(std::wstring(L"\\Google\\Chrome\\Application\\") + ChromeFileName);
}



void ExamGuard::closeBrowser(const std::wstring& profileDirectory)
{
	for (const auto processId : examBrowserProcesses(toLower(profileDirectory)))
	{
		const Handle process(OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, processId));
		if (process.get() && TerminateProcess(process.get(), 0))
		{
			WaitForSingleObject(process.get(), 2000);
		}
	}
}



void ExamGuard::restoreDesktop()
{
	std::thread([]() {
		const DefaultDesktop desktop;
		setTaskbarVisible(true);
	}).join();
}



void ExamGuard::run()
{
	const DefaultDesktop desktop;

	const auto hook = SetWindowsHookExW(WH_KEYBOARD_LL, keyboardHook, GetModuleHandleW(nullptr), 0);

	Enforcer enforcer(m_profileDirectory, m_trustedDirectory, m_violations);

	ExamCountdown countdown;

	// low-level hooks are called through the message queue of this thread
	while (m_stop == false)
	{
		m_browserRunning = enforcer.enforce();
		countdown.update(m_remainingTime);

		const auto end = GetTickCount64() + EnforceInterval;
		for (auto now = GetTickCount64(); now < end; now = GetTickCount64())
		{
			MsgWaitForMultipleObjects(0, nullptr, FALSE, static_cast<DWORD>(end - now), QS_ALLINPUT);
			MSG msg;
			while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
			{
				DispatchMessageW(&msg);
			}
		}
	}

	if (hook)
	{
		UnhookWindowsHookEx(hook);
	}

	setTaskbarVisible(true);
}

#else

ExamGuard::ExamGuard(std::wstring profileDirectory, std::wstring trustedDirectory, ExamViolations& violations) :
	m_profileDirectory(std::move(profileDirectory)),
	m_trustedDirectory(std::move(trustedDirectory)),
	m_violations(violations)
{
}



ExamGuard::~ExamGuard() = default;



bool ExamGuard::isSupported()
{
	return false;
}



std::wstring ExamGuard::edgePath()
{
	return {};
}



std::wstring ExamGuard::chromePath()
{
	return {};
}



void ExamGuard::closeBrowser(const std::wstring&)
{
}



void ExamGuard::restoreDesktop()
{
}



void ExamGuard::run()
{
}

#endif
