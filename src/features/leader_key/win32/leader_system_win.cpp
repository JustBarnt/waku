#include <windows.h>
#include <QtGui/qscreen_platform.h>
#include <shellapi.h>

#include <QGuiApplication>
#include <QScreen>
#include <memory>

#include "features/leader_key/leader_system.h"
#include "kernel/qt/process_names.h"
#include "kernel/win32/window_activation.h"

namespace waku::leader_key {
namespace {

// The screen whose native monitor is `monitor`: QWindowsScreen::handle() is the HMONITOR.
QString screenNameOfMonitor(HMONITOR monitor) {
  if (!monitor) return QString();
  for (QScreen* screen : QGuiApplication::screens()) {
    const auto* native = screen->nativeInterface<QNativeInterface::QWindowsScreen>();
    if (native && native->handle() == monitor) return screen->name();
  }
  return QString();
}

// Documented Win32 only: GetForegroundWindow, MonitorFromWindow, MonitorFromPoint, GetCursorPos,
// ShellExecuteExW, MapVirtualKeyExW, GetKeyboardLayout; windows are raised through
// kernel::raiseWindow.
class Win32LeaderSystem final : public LeaderSystem {
 public:
  std::uintptr_t foregroundWindow() override {
    return reinterpret_cast<std::uintptr_t>(GetForegroundWindow());
  }

  void focusWindow(std::uintptr_t window) override { kernel::raiseWindow(window); }

  QString screenNameFor(std::uintptr_t window) override {
    if (window) {
      const QString name = screenNameOfMonitor(
          MonitorFromWindow(reinterpret_cast<HWND>(window), MONITOR_DEFAULTTONULL));
      if (!name.isEmpty()) return name;
    }
    POINT cursor{};
    if (!GetCursorPos(&cursor)) return QString();
    return screenNameOfMonitor(MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST));
  }

  bool raiseAppWindow(const QString& executable) override {
    for (const kernel::AppWindow& window : kernel::appWindows()) {
      if (kernel::processNamesMatch(executable, window.process)) {
        return kernel::raiseWindow(window.hwnd);
      }
    }
    return false;
  }

  bool open(const QString& target) override {
    // Unchanged: a URL keeps its slashes ("steam://open/friends"). Callers hand in paths with
    // native separators already (expandPath).
    const std::wstring file = target.toStdWString();
    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpVerb = L"open";
    info.lpFile = file.c_str();
    info.nShow = SW_SHOWNORMAL;
    return ShellExecuteExW(&info) != FALSE;
  }

  QString letterForScanCode(unsigned scanCode, bool shift) override {
    // Letters and digits are never extended keys, so only the low byte matters.
    const UINT vk = MapVirtualKeyExW(scanCode & 0xFF, MAPVK_VSC_TO_VK_EX, GetKeyboardLayout(0));
    if (vk >= 'A' && vk <= 'Z') {
      const QChar letter(static_cast<char16_t>(vk));
      return shift ? QString(letter) : QString(letter.toLower());
    }
    if (vk >= '0' && vk <= '9') return QString(QChar(static_cast<char16_t>(vk)));
    return QString();
  }
};

}  // namespace

std::shared_ptr<LeaderSystem> makeWin32LeaderSystem() {
  return std::make_shared<Win32LeaderSystem>();
}

}  // namespace waku::leader_key
