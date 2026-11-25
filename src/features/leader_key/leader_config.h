#pragma once

#include <QByteArray>
#include <QString>
#include <optional>
#include <vector>

namespace waku::leader_key {

// What a node of leader.json does. Leader Key's types plus waku's own (`waku`, a wakuc line).
enum class NodeType {
  Group,        // opens the entries in `children`
  Application,  // a Start menu id or name, an AUMID, or a path to an .exe
  Folder,       // a folder path, opened in Explorer
  Url,          // later: kept in the tree, not run yet
  Command,      // later: kept in the tree, not run yet
  Waku,         // later: a wakuc line, applied to the window that was in front
};

// One node of the key tree, as the file wrote it (Leader Key's JSON: key, type, label, value,
// iconPath, actions).
struct Node {
  QString key;  // one character ("o", "O"), or a key name ("space", "f5"); "" for the root
  NodeType type = NodeType::Group;
  QString label;  // "" when the file has none (see displayLabel)
  QString value;  // what an action runs; "" for a group
  QString iconPath;
  std::vector<Node> children;  // a group's entries, in file order
};

// A node that was skipped, with where it is ("actions[2].actions[0]") and why.
struct ConfigIssue {
  QString path;
  QString message;
};

struct ConfigParse {
  std::optional<Node> root;  // empty when the file as a whole is unusable
  QString error;             // why root is empty
  std::vector<ConfigIssue> issues;
};

// Pure. The text of leader.json. Not JSON, or a root that is not a group: no root and an error.
// A bad node (no key, an unknown key name or type, an action without a value, a key its group
// already has) is skipped with an issue; the rest loads, and the first of two equal keys wins.
ConfigParse parseConfig(const QByteArray& json);

// "actions[2].actions[0]: duplicate key 's'".
QString issueText(const ConfigIssue& issue);

// The label to show: the file's label, else the key for a group, the last segment of the path for
// a folder or an application (without ".exe"), "URL", the first word of a command, or the wakuc
// line itself.
QString displayLabel(const Node& node);

// The type's name as the file spells it ("application").
QString typeName(NodeType type);

// What makes two keys the same key: one character stands for itself, case and all ("o" is not
// "O"); a key name stands for its virtual key, so aliases are equal ("enter" is "return", "Esc"
// is "escape"). nullopt for "" and for a name kernel::virtualKeyForName does not know.
std::optional<QString> canonicalKey(const QString& key);

}  // namespace waku::leader_key
