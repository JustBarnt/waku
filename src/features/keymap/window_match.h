#pragma once

#include <QString>

namespace waku::keymap {

// How `waku:activate-or-launch` finds a window: `target` names the window's executable
// (kernel::processNamesMatch), or else it is a part of the window title (case does not matter).
bool windowMatchesTarget(const QString& target, const QString& processName, const QString& title);

}  // namespace waku::keymap
