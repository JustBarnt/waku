#pragma once

// Header-only fakes for tests (rule S5: only tests include testing/). Nothing here moves a window,
// starts a program or reads the keyboard layout.

#include <QHash>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>
#include <vector>

#include "features/leader_key/leader_system.h"

namespace waku::leader_key {

class FakeLeaderSystem final : public LeaderSystem {
 public:
  std::uintptr_t foregroundWindow() override { return foreground; }
  void focusWindow(std::uintptr_t window) override { focused.push_back(window); }
  QString screenNameFor(std::uintptr_t window) override {
    return screens.value(window, cursorScreen);
  }
  bool raiseAppWindow(const QString& executable) override {
    raised << executable;
    return running.contains(executable.toLower());
  }
  bool open(const QString& target) override {
    opened << target;
    return !refused.contains(target);
  }
  QString letterForScanCode(unsigned scanCode, bool shift) override {
    const QString letter = letters.value(scanCode);
    return shift ? letter.toUpper() : letter;
  }

  std::uintptr_t foreground = 0x100;
  std::vector<std::uintptr_t> focused;  // focusWindow calls, in order
  QHash<std::uintptr_t, QString> screens;
  QString cursorScreen = QStringLiteral("\\\\.\\DISPLAY1");
  QStringList running;               // lower-case executables with a window ("slack.exe")
  QStringList raised;                // raiseAppWindow calls
  QStringList opened;                // open calls
  QStringList refused;               // targets open() refuses
  QHash<unsigned, QString> letters;  // scan code -> lower-case letter on the Latin layout
};

class FakeAppDirectory final : public AppDirectory {
 public:
  std::optional<AppEntry> find(const QString& value) override {
    for (const AppEntry& app : apps) {
      if (app.id.compare(value, Qt::CaseInsensitive) == 0 ||
          app.name.compare(value, Qt::CaseInsensitive) == 0) {
        return app;
      }
    }
    return std::nullopt;
  }
  bool launch(const QString& id) override {
    launched << id;
    return !failing;
  }

  std::vector<AppEntry> apps;
  QStringList launched;
  bool failing = false;
};

}  // namespace waku::leader_key
