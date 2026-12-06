#pragma once

#include <QString>

#include "features/leader_key/leader_config.h"
#include "features/leader_key/leader_system.h"

namespace waku::leader_key {

struct ActionResult {
  bool ok = false;
  QString reason;  // why it failed, for LeaderKey.failed
};

// Runs an action node (not a group). Pure apart from the two interfaces.
//
// application, in this order:
//   1. A path (it ends in ".exe" or has a "\" or "/"; %VAR% and a leading "~" are expanded): raise
//      the top window of that executable, else open the path.
//   2. An app of the catalogue (apps->find): a Store app is launched (which raises a running
//      one); a shortcut raises the window of its target executable, else is launched.
//   3. Anything else: raise the window of that executable name, else open the name (the shell
//      finds App Paths entries and execution aliases: "wt", "wezterm-gui").
// folder: expanded like a path; opened in Explorer when it is a folder.
// url: opened by the shell with the handler of its scheme ("https://...", "steam://...") when it
//   has a scheme of two or more characters; anything else fails as "not a URL".
// command, waku: not supported yet.
ActionResult runAction(const Node& node, LeaderSystem& system, AppDirectory* apps);

// `path` with %VAR% expanded and a leading "~" as the home folder, native separators.
QString expandPath(const QString& path);

// The catalogue entry an application node names, for its label and icon; nullopt for a path or
// when the catalogue does not know it.
std::optional<AppEntry> appFor(const Node& node, AppDirectory* apps);

}  // namespace waku::leader_key
