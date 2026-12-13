// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DemoWindowList.h"

#ifdef _WIN32

#include <windows.h>
#include <dwmapi.h>

namespace
{

// window and monitor coordinates have to be read in physical pixels, independent of the DPI awareness
// of the calling process; SetThreadDpiAwarenessContext() exists since Windows 10 1607
class PhysicalPixelScope
{
public:
	PhysicalPixelScope()
	{
		using SetContextFunction = HANDLE (WINAPI *)(HANDLE);
		const auto user32 = GetModuleHandleW(L"user32.dll");
		m_setContext = user32 ? reinterpret_cast<SetContextFunction>(
								  reinterpret_cast<void*>(GetProcAddress(user32, "SetThreadDpiAwarenessContext")))
							  : nullptr;
		if (m_setContext)
		{
			// DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2
			m_previous = m_setContext(reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-4)));
		}
	}

	~PhysicalPixelScope()
	{
		if (m_setContext && m_previous)
		{
			m_setContext(m_previous);
		}
	}

	PhysicalPixelScope(const PhysicalPixelScope&) = delete;
	PhysicalPixelScope& operator=(const PhysicalPixelScope&) = delete;

private:
	HANDLE (WINAPI *m_setContext)(HANDLE){nullptr};
	HANDLE m_previous{nullptr};
};

HWND toHwnd(std::uintptr_t handle)
{
	return reinterpret_cast<HWND>(handle);
}

bool isCloaked(HWND hwnd)
{
	DWORD cloaked = 0;
	return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

std::wstring windowTitle(HWND hwnd)
{
	const auto length = GetWindowTextLengthW(hwnd);
	if (length <= 0)
	{
		return {};
	}
	std::wstring text(static_cast<size_t>(length) + 1, L'\0');
	const auto copied = GetWindowTextW(hwnd, text.data(), length + 1);
	text.resize(static_cast<size_t>(copied > 0 ? copied : 0));
	return text;
}

bool isShareable(HWND hwnd)
{
	if (IsWindowVisible(hwnd) == FALSE || GetAncestor(hwnd, GA_ROOT) != hwnd || isCloaked(hwnd))
	{
		return false;
	}

	const auto exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
	if ((exStyle & WS_EX_TOOLWINDOW) && (exStyle & WS_EX_APPWINDOW) == 0)
	{
		return false;
	}

	// owned windows (dialogs etc.) are part of their owner
	if (GetWindow(hwnd, GW_OWNER) != nullptr && (exStyle & WS_EX_APPWINDOW) == 0)
	{
		return false;
	}

	return windowTitle(hwnd).empty() == false;
}

struct EnumContext
{
	std::vector<DemoWindowList::Window>* windows;
	unsigned long excludedProcessId;
};

BOOL CALLBACK collectWindow(HWND hwnd, LPARAM lParam)
{
	auto context = reinterpret_cast<EnumContext*>(lParam);
	if (isShareable(hwnd))
	{
		DWORD processId = 0;
		GetWindowThreadProcessId(hwnd, &processId);
		if (context->excludedProcessId == 0 || processId != context->excludedProcessId)
		{
			context->windows->push_back({reinterpret_cast<std::uintptr_t>(hwnd), windowTitle(hwnd), processId});
		}
	}
	return TRUE;
}

BOOL CALLBACK uniteMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM lParam)
{
	auto desktop = reinterpret_cast<RECT*>(lParam);
	MONITORINFO info{};
	info.cbSize = sizeof(info);
	if (GetMonitorInfoW(monitor, &info))
	{
		UnionRect(desktop, desktop, &info.rcMonitor);
	}
	return TRUE;
}

}



std::vector<DemoWindowList::Window> DemoWindowList::windows(unsigned long excludedProcessId)
{
	std::vector<Window> result;
	EnumContext context{&result, excludedProcessId};
	EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&context));
	return result;
}



bool DemoWindowList::isValid(std::uintptr_t handle)
{
	return handle != 0 && IsWindow(toHwnd(handle));
}



bool DemoWindowList::isMinimized(std::uintptr_t handle)
{
	return isValid(handle) && IsIconic(toHwnd(handle));
}



std::wstring DemoWindowList::title(std::uintptr_t handle)
{
	return isValid(handle) ? windowTitle(toHwnd(handle)) : std::wstring{};
}



void DemoWindowList::restore(std::uintptr_t handle)
{
	if (isMinimized(handle))
	{
		ShowWindow(toHwnd(handle), SW_RESTORE);
	}
}



DemoWindowList::Rect DemoWindowList::framebufferRect(std::uintptr_t handle)
{
	if (isValid(handle) == false || IsIconic(toHwnd(handle)))
	{
		return {};
	}

	PhysicalPixelScope physicalPixels;

	// without the invisible resize borders which GetWindowRect() includes; always physical pixels
	RECT window{};
	if (FAILED(DwmGetWindowAttribute(toHwnd(handle), DWMWA_EXTENDED_FRAME_BOUNDS, &window, sizeof(window))) &&
		GetWindowRect(toHwnd(handle), &window) == FALSE)
	{
		return {};
	}

	RECT desktop{};
	EnumDisplayMonitors(nullptr, nullptr, uniteMonitor, reinterpret_cast<LPARAM>(&desktop));

	RECT visible{};
	if (IntersectRect(&visible, &window, &desktop) == FALSE)
	{
		return {};
	}

	return {visible.left - desktop.left, visible.top - desktop.top,
			visible.right - desktop.left, visible.bottom - desktop.top};
}

#else

std::vector<DemoWindowList::Window> DemoWindowList::windows(unsigned long)
{
	return {};
}

bool DemoWindowList::isValid(std::uintptr_t)
{
	return false;
}

bool DemoWindowList::isMinimized(std::uintptr_t)
{
	return false;
}

std::wstring DemoWindowList::title(std::uintptr_t)
{
	return {};
}

void DemoWindowList::restore(std::uintptr_t)
{
}

DemoWindowList::Rect DemoWindowList::framebufferRect(std::uintptr_t)
{
	return {};
}

#endif
