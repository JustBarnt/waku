#pragma once

#include <map>
#include <set>

#include "kernel/qt/hotkeys.h"

namespace waku::kernel {

// One key event as the low-level keyboard hook sees it.
struct HookKeyEvent {
  unsigned virtualKey = 0;
  bool down = false;       // a press or an auto-repeat; false: a release
  bool injected = false;   // LLKHF_INJECTED: SendInput, the hook's own mask key among them
  unsigned modifiers = 0;  // MOD_* bits held right now, read from the system (GetAsyncKeyState)
};

// What the hook does with it.
struct HookDecision {
  bool swallow = false;  // the key never reaches the program in front (or Windows)
  int pressedId = 0;     // > 0: this combination fired; report it to the GUI thread
  // Send the mask key now (an unassigned virtual key, 0xE8): a swallowed key with Win or Alt held
  // leaves the system seeing Win or Alt pressed and released alone, which opens the Start menu or
  // the menu bar of the program in front. Another key in between stops that.
  bool mask = false;
};

// The decisions of the keyboard hook, apart from the hook itself (kernel/win32/keyboard_hook.cpp),
// so they are tested without touching the keyboard. Pure.
//
// - An injected event, and every modifier key, always passes.
// - The press of a listed combination (modifiers exactly as held) is swallowed and fires once; its
//   auto-repeats (while the combination is still held) and its release are swallowed too, so the
//   program in front sees nothing of it. A later press of the key without the combination passes,
//   even if a release was missed.
// - Nothing else is touched. No key is remembered beyond the held set, and nothing is logged.
//
// Threading: the hook thread calls onKey and the GUI thread add and remove; the caller locks.
class KeyHookMatcher {
 public:
  void add(const HotkeyCombo& combo, int id);
  void remove(int id);
  bool empty() const { return byId_.empty(); }
  // Forgets the held keys (the hook was installed again and may have missed their releases).
  void resetHeld() { held_.clear(); }

  HookDecision onKey(const HookKeyEvent& event);

 private:
  std::map<HotkeyCombo, int> byCombo_;
  std::map<int, HotkeyCombo> byId_;
  std::set<unsigned> held_;  // keys whose press was swallowed and that are not released yet
};

// Shift, Ctrl, Alt and Win, either side or generic.
bool isModifierKey(unsigned virtualKey);

}  // namespace waku::kernel
