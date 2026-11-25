#pragma once

#include <QString>
#include <cstdint>
#include <vector>

namespace waku::kernel {

// A window a user would call "the app's window": visible, top level (no owner), titled, and not a
// tool window unless it asks for a taskbar button (WS_EX_APPWINDOW).
struct AppWindow {
  std::uintptr_t hwnd = 0;
  QString process;  // "firefox.exe"; "" when the process cannot be opened (an elevated one)
  QString title;
};

// The app windows of the desktop, front to back (EnumWindows order). GUI thread. Users: keymap
// (activate-or-launch), leader_key (activate-or-launch).
std::vector<AppWindow> appWindows();

// The executable file name of the process that owns `hwnd` ("firefox.exe"); "" for a null window
// or a process that cannot be opened (an elevated one).
QString processNameOfWindow(std::uintptr_t hwnd);

// Restores `hwnd` when it is minimized and brings it to the foreground with forceForegroundFocus.
// False when `hwnd` is not a window. Call it on the thread that received the user's input (the
// key handler), so Windows lets this process set the foreground.
bool raiseWindow(std::uintptr_t hwnd);

}  // namespace waku::kernel
