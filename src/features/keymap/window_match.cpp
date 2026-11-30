#include "features/keymap/window_match.h"

#include "kernel/qt/process_names.h"

namespace waku::keymap {

bool windowMatchesTarget(const QString& target, const QString& processName, const QString& title) {
  if (kernel::processNamesMatch(target, processName)) return true;
  const QString needle = target.trimmed();
  return !needle.isEmpty() && title.contains(needle, Qt::CaseInsensitive);
}

}  // namespace waku::keymap
