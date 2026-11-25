#include "kernel/win32/window_activation.h"

#include <windows.h>

#include <iterator>

#include "kernel/win32/window_focus.h"

namespace waku::kernel {
namespace {

QString titleOfWindow(HWND hwnd) {
  wchar_t buffer[512];
  const int length = GetWindowTextW(hwnd, buffer, static_cast<int>(std::size(buffer)));
  return length > 0 ? QString::fromWCharArray(buffer, length) : QString();
}

BOOL CALLBACK collectWindow(HWND hwnd, LPARAM param) {
  if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr) return TRUE;
  const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
  if ((exStyle & WS_EX_TOOLWINDOW) != 0 && (exStyle & WS_EX_APPWINDOW) == 0) return TRUE;
  AppWindow window;
  window.hwnd = reinterpret_cast<std::uintptr_t>(hwnd);
  window.title = titleOfWindow(hwnd);
  if (window.title.isEmpty()) return TRUE;
  window.process = processNameOfWindow(window.hwnd);
  reinterpret_cast<std::vector<AppWindow>*>(param)->push_back(std::move(window));
  return TRUE;
}

}  // namespace

// OpenProcess and QueryFullProcessImageNameW are documented.
QString processNameOfWindow(std::uintptr_t handle) {
  HWND hwnd = reinterpret_cast<HWND>(handle);
  if (!hwnd) return QString();
  DWORD pid = 0;
  GetWindowThreadProcessId(hwnd, &pid);
  if (pid == 0) return QString();
  HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!process) return QString();
  wchar_t buffer[MAX_PATH * 2];
  DWORD size = static_cast<DWORD>(std::size(buffer));
  const bool ok = QueryFullProcessImageNameW(process, 0, buffer, &size) != 0;
  CloseHandle(process);
  if (!ok) return QString();
  const QString path = QString::fromWCharArray(buffer, static_cast<qsizetype>(size));
  return path.mid(path.lastIndexOf(QLatin1Char('\\')) + 1);
}

std::vector<AppWindow> appWindows() {
  std::vector<AppWindow> windows;
  EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&windows));
  return windows;
}

bool raiseWindow(std::uintptr_t handle) {
  HWND hwnd = reinterpret_cast<HWND>(handle);
  if (!hwnd || !IsWindow(hwnd)) return false;
  if (IsIconic(hwnd)) ShowWindow(hwnd, SW_RESTORE);
  if (GetForegroundWindow() != hwnd) forceForegroundFocus(handle);
  return true;
}

}  // namespace waku::kernel
