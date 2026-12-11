#include <windows.h>
#include <shellapi.h>

#include <QDebug>
#include <QDir>
#include <QFileInfo>
#include <string>
#include <thread>

#include "features/apps/apps_platform.h"
#include "kernel/win32/app_activation.h"
#include "kernel/win32/com_scope.h"
#include "kernel/win32/shell_launch.h"

namespace waku::apps {
namespace {

// Starts `file` on a detached worker thread, as kernel::shellRunElevated does, and returns at once.
// ShellExecuteEx returns only once the program has started, and that takes as long as whatever is
// in the way: an antivirus that holds the start to analyse or sandbox the program, a slow network
// share. On the GUI thread the whole shell froze meanwhile (AVG sandboxing a program started from
// the launcher). True means the request was handed over; a refusal is only logged.
bool shellExecute(const QString& file, const QString& parameters = QString()) {
  const std::wstring nativeFile = QDir::toNativeSeparators(file).toStdWString();
  const std::wstring params = parameters.toStdWString();
  std::thread([nativeFile, params] {
    const kernel::ComScope com(kernel::ComApartment::SingleThreaded, true);
    SHELLEXECUTEINFOW info = {};
    info.cbSize = sizeof(info);
    // NOASYNC: the call finishes its work before it returns, since this thread ends right after.
    info.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    info.lpFile = nativeFile.c_str();
    info.lpParameters = params.empty() ? nullptr : params.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
      const DWORD error = GetLastError();
      qWarning().noquote() << "apps: cannot start" << QString::fromStdWString(nativeFile) << "error"
                           << error;
    }
  }).detach();
  return true;
}

bool launch(const AppRecord& app, LaunchMode mode) {
  switch (mode) {
    case LaunchMode::Normal:
      if (app.kind == AppKind::Store) {
        if (app.aumid.isEmpty()) return false;
        // Raise the window of a running app; otherwise start it.
        if (waku::kernel::activateAppByAumid(app.aumid)) return true;
        return shellExecute(QStringLiteral("shell:AppsFolder\\") + app.aumid);
      }
      return !app.path.isEmpty() && shellExecute(app.path);
    case LaunchMode::NewInstance:
      // No activateAppByAumid: the shell is asked to start the app and the app decides whether that
      // opens a window. A shortcut always starts a new process.
      if (app.kind == AppKind::Store) {
        if (app.aumid.isEmpty()) return false;
        return shellExecute(QStringLiteral("shell:AppsFolder\\") + app.aumid);
      }
      return !app.path.isEmpty() && shellExecute(app.path);
    case LaunchMode::Admin:
      // A packaged app starts elevated only through its execution alias.
      // On a worker thread (kernel::shellRunElevated): true means the request was handed over, a
      // declined UAC prompt is only logged.
      if (app.kind == AppKind::Store) {
        if (app.elevationAlias.isEmpty()) return false;
        waku::kernel::shellRunElevated(app.elevationAlias);
        return true;
      }
      if (app.path.isEmpty()) return false;
      waku::kernel::shellRunElevated(app.path);
      return true;
    case LaunchMode::OpenLocation: {
      if (app.kind == AppKind::Store) return false;
      const QString file =
          !app.target.isEmpty() && QFileInfo::exists(app.target) ? app.target : app.path;
      if (file.isEmpty()) return false;
      return shellExecute(
          QStringLiteral("explorer.exe"),
          QStringLiteral("/select,\"") + QDir::toNativeSeparators(file) + QStringLiteral("\""));
    }
  }
  return false;
}

}  // namespace

AppLauncher makeWin32Launcher() { return &launch; }

}  // namespace waku::apps
