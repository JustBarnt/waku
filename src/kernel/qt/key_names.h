#pragma once

#include <QString>
#include <optional>

#include "kernel/qt/hotkeys.h"

namespace waku::kernel {

// The one hotkey syntax of waku: `GlobalShortcut.keys`, the wallpaper gallery hotkey and the keys
// file of wakukeys (whkd syntax) all read their combinations here.
//
// Key names are the Windows virtual-key names without `VK_` (the list whkd takes from the
// win-hotkeys crate), in any case, plus a few aliases (`enter`, `esc`, `pageup`, `backspace`). A
// letter or a digit stands for itself. nullopt for an unknown name or a modifier.
std::optional<unsigned> virtualKeyForName(const QString& name);

// The MOD_* bit of a modifier name: alt (`menu`), ctrl (`control`), shift, win (`windows`,
// `super`, `meta`), in any case. `lalt`, `rctrl` ... count as the plain modifier: RegisterHotKey
// cannot tell left from right. nullopt for anything else.
std::optional<unsigned> modifierForName(const QString& name);

struct HotkeyParse {
  std::optional<HotkeyCombo> combo;
  // The text started with `!`: when Windows already owns the combination (win+space), take it
  // with the low-level keyboard hook (Hotkeys::add). Not part of the combination itself.
  bool takeOver = false;
  QString error;  // set when combo is empty, e.g. "unknown key 'banana'"
};

// "alt+e", "Ctrl + Shift + F5", "alt + shift + oem_4": modifiers and exactly one key, separated by
// `+`; spaces around a name do not matter. A leading `!` ("!win+space") sets takeOver. An empty
// name ("alt++e", a trailing `+`), an unknown name, two keys or no key is an error.
HotkeyParse parseHotkeyCombo(const QString& text);

}  // namespace waku::kernel
