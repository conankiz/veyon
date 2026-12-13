// SPDX-FileCopyrightText: 2026 Veyon Community
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Top-level application windows of the current desktop which can be shared in a demo (Windows only,
// empty elsewhere). Kept free of Qt so it can be compiled and checked on its own.
namespace DemoWindowList
{

struct Rect
{
	int left{0};
	int top{0};
	int right{0};
	int bottom{0};

	bool isEmpty() const
	{
		return right <= left || bottom <= top;
	}
};

struct Window
{
	std::uintptr_t handle{0};
	std::wstring title;
	unsigned long processId{0};
};

// visible, titled, uncloaked top-level windows in Z order, without windows of the given process
std::vector<Window> windows(unsigned long excludedProcessId = 0);

bool isValid(std::uintptr_t handle);
bool isMinimized(std::uintptr_t handle);
std::wstring title(std::uintptr_t handle);

// whether another window lies on top of a part of the window which is on the screen; windows of the
// same process (menus, tooltips, dialogs of the application) don't count
bool isCovered(std::uintptr_t handle);

// restores a minimized window, so that it can be seen
void restore(std::uintptr_t handle);

// the window's visible area in the coordinates of the screen framebuffer which the demo server
// sends, i.e. physical pixels relative to the top left corner of the virtual desktop, clipped to it;
// empty if the window doesn't exist, is minimized or off-screen
Rect framebufferRect(std::uintptr_t handle);

}
