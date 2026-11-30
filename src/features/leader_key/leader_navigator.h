#pragma once

#include <QString>
#include <QStringList>
#include <memory>
#include <vector>

#include "features/leader_key/leader_config.h"

namespace waku::leader_key {

// What a key press did.
struct PressOutcome {
  enum class Kind {
    EnteredGroup,  // `node` is the group now shown
    Run,           // `node` is the action to run; the overlay closes first
    Rejected,      // no entry of the current group has that key; nothing changed
  };
  Kind kind = Kind::Rejected;
  const Node* node = nullptr;  // null when rejected
};

// Where the user is in the key tree: the groups entered below the root. Pure, no Qt event code.
// The tree is shared and never changes under the navigator: a reload gives it a new root
// (setRoot), which starts again at the root. Node pointers it hands out stay valid until then.
class Navigator {
 public:
  explicit Navigator(std::shared_ptr<const Node> root = {});

  // A new tree (a reload): back at its root. Null: an empty root group.
  void setRoot(std::shared_ptr<const Node> root);
  // Back at the root (the overlay opens).
  void reset();

  // The group whose entries are shown.
  const Node& current() const;
  // The groups entered, root excluded, outermost first (breadcrumbs).
  const std::vector<const Node*>& path() const { return path_; }
  bool atRoot() const { return path_.empty(); }

  // A key of the current group. `text` is what the key typed ("o", "O", " "); `fallbacks` are the
  // key itself when the text matches nothing: key names ("left", "f5") or the character of the
  // key on a Latin layout ("o"), tried in order. A group is entered, an action is returned to run
  // (the navigator stays where it is), anything else is rejected.
  PressOutcome press(const QString& text, const QStringList& fallbacks = {});
  // Up one group. False at the root: the caller closes the overlay.
  bool back();

 private:
  const Node* find(const QString& candidate) const;

  std::shared_ptr<const Node> root_;
  std::vector<const Node*> path_;
};

// The key name of a Qt key code for keys that type no text ("left", "f5", "enter", "space",
// "pageup"), as kernel::virtualKeyForName knows them; "" for any other key.
QString keyNameForQtKey(int qtKey);

// Shift, Ctrl, Alt, AltGr, Win (Meta, Super) and Caps Lock: pressed on their own they are part of
// the next key, not a key of the tree.
bool isModifierQtKey(int qtKey);

}  // namespace waku::leader_key
