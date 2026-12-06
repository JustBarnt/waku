#pragma once

#include <QString>
#include <cstdint>
#include <memory>
#include <optional>

namespace waku::leader_key {

// What the leader key needs from the machine. The Windows version is win32/leader_system_win.cpp;
// tests use testing/leader_fakes.h, so no test moves a window, starts a program or reads the
// keyboard layout. GUI thread.
class LeaderSystem {
 public:
  virtual ~LeaderSystem() = default;

  // The window in front (an HWND), 0 when there is none.
  virtual std::uintptr_t foregroundWindow() = 0;
  // Gives `window` the focus again (restored if minimized); nothing when it is gone or 0.
  virtual void focusWindow(std::uintptr_t window) = 0;
  // QScreen::name() of the monitor of `window`, else of the one under the cursor; "" unknown.
  virtual QString screenNameFor(std::uintptr_t window) = 0;
  // Brings the top window of the executable `executable` ("slack.exe") to the front. False when
  // it has none.
  virtual bool raiseAppWindow(const QString& executable) = 0;
  // Opens `target` the way Explorer does (ShellExecuteEx, verb open): starts a program (a path,
  // an App Paths name, an execution alias), opens a folder, or opens a URL with the handler of its
  // scheme. `target` reaches the shell unchanged, so a path must already use native separators.
  // False when the shell refused.
  virtual bool open(const QString& target) = 0;
  // The letter or digit of a key by its scan code on the overlay's keyboard layout ("o", or "O"
  // with `shift`); "" for any other key.
  virtual QString letterForScanCode(unsigned scanCode, bool shift) = 0;
};

// One app of the Start menu catalogue.
struct AppEntry {
  QString id;            // the catalogue id (a shortcut path or an AUMID)
  QString name;          // "Slack"
  QString startupClass;  // the target's file name without ".exe" ("slack"); "" for none
  bool storeApp = false;
};

// The app catalogue (waku.services.AppsService in a running waku). The composition root wires it
// (src/app/waku/leader_glue.h); without it only paths and names the shell can open work.
class AppDirectory {
 public:
  virtual ~AppDirectory() = default;
  // The app `value` names: a catalogue id, else the best match by name or executable.
  virtual std::optional<AppEntry> find(const QString& value) = 0;
  // Starts the app; a Store app that runs is raised instead. True when the shell accepted it.
  virtual bool launch(const QString& id) = 0;
};

// The Windows LeaderSystem (win32/leader_system_win.cpp).
std::shared_ptr<LeaderSystem> makeWin32LeaderSystem();

}  // namespace waku::leader_key
