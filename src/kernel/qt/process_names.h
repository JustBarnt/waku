#pragma once

#include <QString>

namespace waku::kernel {

// True when `name` and `process` are the same executable: case does not matter and `.exe` may be
// left out on either side ("Firefox" matches "firefox.exe"). An empty name matches nothing. Users:
// keymap (per-app rules, the blacklist, activate-or-launch), leader_key (activate-or-launch),
// tiling (isSameWindow).
bool processNamesMatch(const QString& name, const QString& process);

}  // namespace waku::kernel
