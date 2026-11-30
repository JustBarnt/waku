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

bool isModifierQtKey(int qtKey) {
  switch (qtKey) {
    case Qt::Key_Shift:
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_Super_L:
    case Qt::Key_Super_R:
    case Qt::Key_CapsLock:
      return true;
    default:
      return false;
  }
}

QString keyNameForQtKey(int qtKey) {
  if (qtKey >= Qt::Key_F1 && qtKey <= Qt::Key_F24) {
    return QStringLiteral("f%1").arg(qtKey - Qt::Key_F1 + 1);
  }
  switch (qtKey) {
    case Qt::Key_Left:
      return QStringLiteral("left");
    case Qt::Key_Right:
      return QStringLiteral("right");
    case Qt::Key_Up:
      return QStringLiteral("up");
    case Qt::Key_Down:
      return QStringLiteral("down");
    case Qt::Key_Return:
    case Qt::Key_Enter:
      return QStringLiteral("enter");
    case Qt::Key_Tab:
      return QStringLiteral("tab");
    case Qt::Key_Space:
      return QStringLiteral("space");
    case Qt::Key_Home:
      return QStringLiteral("home");
    case Qt::Key_End:
      return QStringLiteral("end");
    case Qt::Key_PageUp:
      return QStringLiteral("pageup");
    case Qt::Key_PageDown:
      return QStringLiteral("pagedown");
    case Qt::Key_Insert:
      return QStringLiteral("insert");
    case Qt::Key_Delete:
      return QStringLiteral("delete");
    default:
      return QString();
  }
}

}  // namespace waku::leader_key
