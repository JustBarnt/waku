#include <windows.h>

#include <QProcessEnvironment>
#include <QString>
#include <vector>

#include "features/keymap/keymap_action.h"
#include "features/keymap/keymap_system.h"
#include "features/keymap/window_match.h"
#include "kernel/qt/process_names.h"
#include "kernel/win32/shell_launch.h"
#include "kernel/win32/window_activation.h"

namespace waku::keymap {
namespace {

class Win32WindowSystem final : public WindowSystem {
 public:
  QString foregroundProcessName() override {
    return kernel::processNameOfWindow(reinterpret_cast<std::uintptr_t>(GetForegroundWindow()));
  }

  bool activateWindow(const QString& target) override {
    const std::vector<kernel::AppWindow> windows = kernel::appWindows();  // front to back
    // The executable wins over a title that merely contains the word.
    const kernel::AppWindow* found = nullptr;
    for (const kernel::AppWindow& window : windows) {
      if (kernel::processNamesMatch(target, window.process)) {
        found = &window;
        break;
      }
    }
    if (!found) {
      for (const kernel::AppWindow& window : windows) {
        if (windowMatchesTarget(target, QString(), window.title)) {
          found = &window;
          break;
        }
      }
    }
    return found && kernel::raiseWindow(found->hwnd);
  }

  void allowForeground(unsigned long pid) override {
    AllowSetForegroundWindow(static_cast<DWORD>(pid));
  }
};

class Win32ProcessLauncher final : public ProcessLauncher {
 public:
  explicit Win32ProcessLauncher(QString pathPrefix) : pathPrefix_(std::move(pathPrefix)) {}

  bool launch(const ShellInvocation& invocation) override {
    // Read the environment each time: it is cheap and follows a changed PATH of the session.
    const QProcessEnvironment environment =
        withPathPrefix(QProcessEnvironment::systemEnvironment(), pathPrefix_);
    return kernel::startDetachedHidden(invocation.program, invocation.args, invocation.nativeArgs,
                                       &environment);
  }

 private:
  QString pathPrefix_;
};

}  // namespace

std::unique_ptr<WindowSystem> makeWin32WindowSystem() {
  return std::make_unique<Win32WindowSystem>();
}

std::unique_ptr<ProcessLauncher> makeWin32ProcessLauncher(const QString& pathPrefix) {
  return std::make_unique<Win32ProcessLauncher>(pathPrefix);
}

}  // namespace waku::keymap
