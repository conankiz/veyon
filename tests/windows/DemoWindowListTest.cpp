// Checks DemoWindowList on a real Windows desktop: built and run by the Windows CI workflow.
#include <windows.h>
#include <dwmapi.h>

#include <cstdio>
#include <cstdlib>

#include "../../plugins/demo/DemoWindowList.h"

static int failures = 0;

#define CHECK(condition) \
	do { if (!(condition)) { std::printf("FAILED line %d: %s\n", __LINE__, #condition); ++failures; } } while (0)

static void pump()
{
	MSG msg;
	for (int i = 0; i < 20; ++i)
	{
		while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
		Sleep(25);
	}
}

static RECT desktopRect()
{
	RECT desktop{};
	EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
		MONITORINFO info{};
		info.cbSize = sizeof(info);
		GetMonitorInfoW(monitor, &info);
		UnionRect(reinterpret_cast<RECT*>(data), reinterpret_cast<RECT*>(data), &info.rcMonitor);
		return TRUE;
	}, reinterpret_cast<LPARAM>(&desktop));
	return desktop;
}

int main()
{
	SetProcessDPIAware();

	WNDCLASSW windowClass{};
	windowClass.lpfnWndProc = DefWindowProcW;
	windowClass.hInstance = GetModuleHandleW(nullptr);
	windowClass.lpszClassName = L"VeyonDemoWindowListTest";
	RegisterClassW(&windowClass);

	const auto desktop = desktopRect();
	std::printf("desktop: %ld,%ld - %ld,%ld\n", desktop.left, desktop.top, desktop.right, desktop.bottom);

	auto hwnd = CreateWindowExW(0, windowClass.lpszClassName, L"Veyon demo window test", WS_OVERLAPPEDWINDOW,
								desktop.left + 100, desktop.top + 80, 400, 300, nullptr, nullptr, windowClass.hInstance, nullptr);
	ShowWindow(hwnd, SW_SHOWNORMAL);
	pump();

	const auto handle = reinterpret_cast<std::uintptr_t>(hwnd);

	bool listed = false;
	for (const auto& window : DemoWindowList::windows())
	{
		std::printf("window: %ls\n", window.title.c_str());
		listed = listed || window.handle == handle;
	}
	CHECK(listed);
	CHECK(DemoWindowList::title(handle) == L"Veyon demo window test");

	bool listedWhenExcluded = false;
	for (const auto& window : DemoWindowList::windows(GetCurrentProcessId()))
	{
		listedWhenExcluded = listedWhenExcluded || window.handle == handle;
	}
	CHECK(listedWhenExcluded == false);

	RECT frame{};
	DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame));
	auto rect = DemoWindowList::framebufferRect(handle);
	std::printf("frame: %ld,%ld - %ld,%ld  framebuffer rect: %d,%d - %d,%d\n",
				frame.left, frame.top, frame.right, frame.bottom, rect.left, rect.top, rect.right, rect.bottom);
	CHECK(rect.isEmpty() == false);
	CHECK(rect.left == frame.left - desktop.left);
	CHECK(rect.top == frame.top - desktop.top);
	CHECK(rect.right - rect.left == frame.right - frame.left);
	CHECK(rect.bottom - rect.top == frame.bottom - frame.top);

	// follows moves and resizes
	SetWindowPos(hwnd, nullptr, desktop.left + 200, desktop.top + 150, 500, 350, SWP_NOZORDER);
	pump();
	const auto moved = DemoWindowList::framebufferRect(handle);
	CHECK(moved.left == rect.left + 100);
	CHECK(moved.top == rect.top + 70);
	CHECK(moved.right - moved.left == (rect.right - rect.left) + 100);

	// clipped to the desktop
	SetWindowPos(hwnd, nullptr, desktop.left - 150, desktop.top + 150, 500, 350, SWP_NOZORDER);
	pump();
	const auto clipped = DemoWindowList::framebufferRect(handle);
	CHECK(clipped.left == 0);
	CHECK(clipped.right < 500);

	// minimized: no area, restore() brings it back
	ShowWindow(hwnd, SW_MINIMIZE);
	pump();
	CHECK(DemoWindowList::isMinimized(handle));
	CHECK(DemoWindowList::framebufferRect(handle).isEmpty());
	DemoWindowList::restore(handle);
	pump();
	CHECK(DemoWindowList::isMinimized(handle) == false);
	CHECK(DemoWindowList::framebufferRect(handle).isEmpty() == false);

	// closed
	DestroyWindow(hwnd);
	pump();
	CHECK(DemoWindowList::isValid(handle) == false);
	CHECK(DemoWindowList::framebufferRect(handle).isEmpty());

	std::printf(failures ? "%d check(s) failed\n" : "all checks passed\n", failures);
	return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
