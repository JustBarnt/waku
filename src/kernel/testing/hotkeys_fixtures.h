#pragma once

// Header-only fakes for tests (rule S5: only tests include testing/). A fake hotkey backend never
// calls the Windows API, so a test never takes a real key or hooks the keyboard on the user's
// machine.

#include <map>
#include <memory>
#include <set>

#include "kernel/qt/hotkeys.h"

namespace waku::kernel {

class FakeHotkeyBackend final : public HotkeyBackend {
 public:
  RegisterResult registerKey(const HotkeyCombo& combo, int id) override {
    if (taken.contains(combo)) return RegisterResult::Taken;
    if (failing) return RegisterResult::Failed;
    registered[id] = combo;
    ++registerCalls;
    return RegisterResult::Registered;
  }
  void unregisterKey(int id) override {
    registered.erase(id);
    ++unregisterCalls;
  }
  // The user presses `combo`: every registered id on it fires.
  bool press(const HotkeyCombo& combo) {
    for (const auto& [id, registeredCombo] : registered) {
      if (registeredCombo == combo) {
        emitPressed(id);
        return true;
      }
    }
    return false;
  }

  std::set<HotkeyCombo> taken;  // combinations "another program" (or Windows) owns
  bool failing = false;         // every other registration fails (a hook that cannot install)
  std::map<int, HotkeyCombo> registered;
  int registerCalls = 0;
  int unregisterCalls = 0;
};

// Installs a fake backend and a fake keyboard hook in the Hotkeys singleton for one test and
// restores the default after. Make it first, so the shortcuts die before it does.
class ScopedFakeHotkeys {
 public:
  ScopedFakeHotkeys() {
    auto fake = std::make_unique<FakeHotkeyBackend>();
    backend = fake.get();
    Hotkeys::instance().setBackendForTests(std::move(fake));
    auto fakeHook = std::make_unique<FakeHotkeyBackend>();
    hook = fakeHook.get();
    Hotkeys::instance().setHookBackendForTests(std::move(fakeHook));
  }
  ~ScopedFakeHotkeys() { Hotkeys::instance().resetForTests(); }
  ScopedFakeHotkeys(const ScopedFakeHotkeys&) = delete;
  ScopedFakeHotkeys& operator=(const ScopedFakeHotkeys&) = delete;

  FakeHotkeyBackend* backend = nullptr;
  FakeHotkeyBackend* hook = nullptr;  // the keyboard hook: takes what `backend` refuses as taken
};

}  // namespace waku::kernel
