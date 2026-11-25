#include "features/leader_key/leader_navigator.h"

namespace waku::leader_key {
namespace {

const Node& emptyRoot() {
  static const Node root;
  return root;
}

// The name of a key whose text is a control or blank character, so a "space" entry matches the
// " " that the space bar types.
QString nameOfText(const QString& text) {
  if (text == QLatin1String(" ")) return QStringLiteral("space");
  if (text == QLatin1String("\t")) return QStringLiteral("tab");
  if (text == QLatin1String("\r") || text == QLatin1String("\n")) return QStringLiteral("enter");
  return QString();
}

}  // namespace

Navigator::Navigator(std::shared_ptr<const Node> root) : root_(std::move(root)) {}

void Navigator::setRoot(std::shared_ptr<const Node> root) {
  root_ = std::move(root);
  path_.clear();
}

void Navigator::reset() { path_.clear(); }

const Node& Navigator::current() const {
  if (!path_.empty()) return *path_.back();
  return root_ ? *root_ : emptyRoot();
}

const Node* Navigator::find(const QString& candidate) const {
  const std::optional<QString> wanted = canonicalKey(candidate);
  if (!wanted) return nullptr;
  for (const Node& child : current().children) {
    if (canonicalKey(child.key) == wanted) return &child;
  }
  return nullptr;
}

PressOutcome Navigator::press(const QString& text, const QStringList& fallbacks) {
  QStringList candidates;
  if (!text.isEmpty()) {
    candidates << text;
    const QString name = nameOfText(text);
    if (!name.isEmpty()) candidates << name;
  }
  candidates << fallbacks;
  for (const QString& candidate : candidates) {
    const Node* node = find(candidate);
    if (!node) continue;
    if (node->type == NodeType::Group) {
      path_.push_back(node);
      return {PressOutcome::Kind::EnteredGroup, node};
    }
    return {PressOutcome::Kind::Run, node};
  }
  return {};
}

bool Navigator::back() {
  if (path_.empty()) return false;
  path_.pop_back();
  return true;
}

}  // namespace waku::leader_key
