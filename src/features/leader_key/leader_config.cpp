#include "features/leader_key/leader_config.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>
#include <algorithm>

#include "kernel/qt/key_names.h"

namespace waku::leader_key {
namespace {

std::optional<NodeType> typeForName(const QString& name) {
  if (name == QLatin1String("group")) return NodeType::Group;
  if (name == QLatin1String("application")) return NodeType::Application;
  if (name == QLatin1String("folder")) return NodeType::Folder;
  if (name == QLatin1String("url")) return NodeType::Url;
  if (name == QLatin1String("command")) return NodeType::Command;
  if (name == QLatin1String("waku")) return NodeType::Waku;
  return std::nullopt;
}

QString childPath(const QString& parent, qsizetype index) {
  const QString own = QStringLiteral("actions[%1]").arg(index);
  return parent.isEmpty() ? own : parent + QLatin1Char('.') + own;
}

// The last segment of a path ("C:\Tools\wt.exe" -> "wt.exe"), without a trailing separator.
QString lastSegment(QString path) {
  while (path.endsWith(QLatin1Char('\\')) || path.endsWith(QLatin1Char('/'))) path.chop(1);
  const qsizetype cut =
      std::max(path.lastIndexOf(QLatin1Char('\\')), path.lastIndexOf(QLatin1Char('/')));
  return path.mid(cut + 1);
}

class Reader {
 public:
  std::vector<ConfigIssue> issues;

  // The entries of `actions` under `group`, each checked; bad ones are skipped with an issue.
  void readChildren(const QJsonArray& actions, const QString& path, Node* group) {
    QSet<QString> keys;
    for (qsizetype i = 0; i < actions.size(); ++i) {
      const QString at = childPath(path, i);
      std::optional<Node> node = readNode(actions.at(i), at);
      if (!node) continue;
      const QString canonical = canonicalKey(node->key).value_or(QString());
      if (keys.contains(canonical)) {
        issue(at, QStringLiteral("duplicate key '%1'; the first one wins").arg(node->key));
        continue;
      }
      keys.insert(canonical);
      group->children.push_back(std::move(*node));
    }
  }

 private:
  void issue(const QString& path, const QString& message) { issues.push_back({path, message}); }

  std::optional<Node> readNode(const QJsonValue& value, const QString& path) {
    if (!value.isObject()) {
      issue(path, QStringLiteral("not an object"));
      return std::nullopt;
    }
    const QJsonObject object = value.toObject();
    Node node;
    node.key = object.value(QStringLiteral("key")).toString();
    if (node.key.isEmpty()) {
      issue(path, QStringLiteral("no key"));
      return std::nullopt;
    }
    if (!canonicalKey(node.key)) {
      issue(path, QStringLiteral("unknown key name '%1' (one character, or a name such as "
                                 "space, enter, f5, left)")
                      .arg(node.key));
      return std::nullopt;
    }
    const QString typeText = object.value(QStringLiteral("type")).toString();
    const std::optional<NodeType> type = typeForName(typeText);
    if (!type) {
      issue(path, typeText.isEmpty() ? QStringLiteral("no type")
                                     : QStringLiteral("unknown type '%1'").arg(typeText));
      return std::nullopt;
    }
    node.type = *type;
    node.label = object.value(QStringLiteral("label")).toString();
    node.iconPath = object.value(QStringLiteral("iconPath")).toString();
    if (node.type == NodeType::Group) {
      readChildren(object.value(QStringLiteral("actions")).toArray(), path, &node);
      return node;
    }
    node.value = object.value(QStringLiteral("value")).toString().trimmed();
    if (node.value.isEmpty()) {
      issue(path, QStringLiteral("%1 '%2' has no value").arg(typeName(node.type), node.key));
      return std::nullopt;
    }
    return node;
  }
};

}  // namespace

std::optional<QString> canonicalKey(const QString& key) {
  if (key.isEmpty()) return std::nullopt;
  // One character, a surrogate pair included ("é", an emoji): itself.
  if (key.toUcs4().size() == 1) return key;
  const std::optional<unsigned> vk = kernel::virtualKeyForName(key);
  if (!vk) return std::nullopt;
  return QStringLiteral("vk:%1").arg(*vk, 2, 16, QLatin1Char('0'));
}

ConfigParse parseConfig(const QByteArray& json) {
  ConfigParse result;
  QJsonParseError parseError{};
  const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
  if (parseError.error != QJsonParseError::NoError) {
    result.error = QStringLiteral("not JSON: %1 at offset %2")
                       .arg(parseError.errorString())
                       .arg(parseError.offset);
    return result;
  }
  if (!doc.isObject()) {
    result.error = QStringLiteral("the root is not an object");
    return result;
  }
  const QJsonObject object = doc.object();
  const QString type = object.value(QStringLiteral("type")).toString();
  if (type != QLatin1String("group")) {
    result.error = QStringLiteral("the root is not a group (\"type\": \"group\")");
    return result;
  }
  Node root;
  root.type = NodeType::Group;
  root.label = object.value(QStringLiteral("label")).toString();
  Reader reader;
  reader.readChildren(object.value(QStringLiteral("actions")).toArray(), QString(), &root);
  result.issues = std::move(reader.issues);
  result.root = std::move(root);
  return result;
}

QString issueText(const ConfigIssue& issue) {
  return issue.path.isEmpty() ? issue.message : issue.path + QStringLiteral(": ") + issue.message;
}

QString typeName(NodeType type) {
  switch (type) {
    case NodeType::Group:
      return QStringLiteral("group");
    case NodeType::Application:
      return QStringLiteral("application");
    case NodeType::Folder:
      return QStringLiteral("folder");
    case NodeType::Url:
      return QStringLiteral("url");
    case NodeType::Command:
      return QStringLiteral("command");
    case NodeType::Waku:
      return QStringLiteral("waku");
  }
  return QString();
}

QString displayLabel(const Node& node) {
  if (!node.label.trimmed().isEmpty()) return node.label;
  switch (node.type) {
    case NodeType::Group:
      return node.key;
    case NodeType::Application: {
      QString name = lastSegment(node.value);
      if (name.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) name.chop(4);
      return name;
    }
    case NodeType::Folder:
      return lastSegment(node.value);
    case NodeType::Url:
      return QStringLiteral("URL");
    case NodeType::Command:
      return node.value.section(QLatin1Char(' '), 0, 0, QString::SectionSkipEmpty);
    case NodeType::Waku:
      return node.value;
  }
  return node.value;
}

}  // namespace waku::leader_key
