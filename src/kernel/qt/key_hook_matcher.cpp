#include "kernel/qt/key_hook_matcher.h"

namespace waku::kernel {
namespace {

constexpr unsigned kModAlt = 1;
constexpr unsigned kModWin = 8;

}  // namespace

bool isModifierKey(unsigned virtualKey) {
  switch (virtualKey) {
    case 0x10:  // VK_SHIFT
    case 0x11:  // VK_CONTROL
    case 0x12:  // VK_MENU
    case 0x5B:  // VK_LWIN
    case 0x5C:  // VK_RWIN
    case 0xA0:  // VK_LSHIFT
    case 0xA1:  // VK_RSHIFT
    case 0xA2:  // VK_LCONTROL
    case 0xA3:  // VK_RCONTROL
    case 0xA4:  // VK_LMENU
    case 0xA5:  // VK_RMENU
      return true;
    default:
      return false;
  }
}

void KeyHookMatcher::add(const HotkeyCombo& combo, int id) {
  remove(id);
  byCombo_[combo] = id;
  byId_[id] = combo;
}

void KeyHookMatcher::remove(int id) {
  const auto found = byId_.find(id);
  if (found == byId_.end()) return;
  byCombo_.erase(found->second);
  byId_.erase(found);
}

HookDecision KeyHookMatcher::onKey(const HookKeyEvent& event) {
  HookDecision decision;
  if (event.injected || isModifierKey(event.virtualKey)) return decision;
  if (!event.down) {
    decision.swallow = held_.erase(event.virtualKey) > 0;
    return decision;
  }
  const auto found = byCombo_.find(HotkeyCombo{event.modifiers, event.virtualKey});
  if (held_.contains(event.virtualKey)) {
    // An auto-repeat of a press already swallowed: swallow it again, fire nothing. Only while the
    // same combination is held: a release the hook missed must not swallow the key for good.
    if (found != byCombo_.end()) {
      decision.swallow = true;
      return decision;
    }
    held_.erase(event.virtualKey);
  }
  if (found == byCombo_.end()) return decision;
  held_.insert(event.virtualKey);
  decision.swallow = true;
  decision.pressedId = found->second;
  decision.mask = (event.modifiers & (kModWin | kModAlt)) != 0;
  return decision;
}

}  // namespace waku::kernel
