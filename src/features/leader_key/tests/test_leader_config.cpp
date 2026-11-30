#include <gtest/gtest.h>

#include <QFile>
#include <QStringList>

#include "features/leader_key/leader_config.h"

using namespace waku::leader_key;

namespace {

// Leader Key's default config (UserConfig.swift, defaultConfig), with Windows values.
constexpr char kLeaderKeyDefault[] = R"({
  "type": "group",
  "actions": [
    { "key": "t", "type": "application", "value": "Windows Terminal" },
    {
      "key": "o",
      "type": "group",
      "actions": [
        { "key": "s", "type": "application", "value": "Slack" },
        { "key": "e", "type": "application", "value": "C:\\Program Files\\Mozilla Thunderbird\\thunderbird.exe" },
        { "key": "d", "type": "folder", "value": "~\\Downloads", "label": "Downloads" }
      ]
    },
    {
      "key": "r",
      "type": "group",
      "label": "Raycast",
      "actions": [
        { "key": "e", "type": "url", "value": "raycast://extensions/raycast/emoji-symbols/search-emoji-symbols" }
      ]
    }
  ]
})";

ConfigParse parse(const char* json) { return parseConfig(QByteArray(json)); }

QStringList issueTexts(const ConfigParse& result) {
  QStringList lines;
  for (const ConfigIssue& issue : result.issues) lines << issueText(issue);
  return lines;
}

}  // namespace

TEST(LeaderConfig, ReadsLeaderKeysFormat) {
  const ConfigParse result = parse(kLeaderKeyDefault);
  ASSERT_TRUE(result.root.has_value()) << result.error.toStdString();
  EXPECT_TRUE(result.issues.empty()) << issueTexts(result).join(u'\n').toStdString();
  const Node& root = *result.root;
  EXPECT_EQ(root.type, NodeType::Group);
  ASSERT_EQ(root.children.size(), 3u);
  EXPECT_EQ(root.children[0].key, QStringLiteral("t"));
  EXPECT_EQ(root.children[0].type, NodeType::Application);
  EXPECT_EQ(root.children[0].value, QStringLiteral("Windows Terminal"));
  const Node& open = root.children[1];
  EXPECT_EQ(open.type, NodeType::Group);
  ASSERT_EQ(open.children.size(), 3u);
  EXPECT_EQ(open.children[0].value, QStringLiteral("Slack"));
  EXPECT_EQ(open.children[2].type, NodeType::Folder);
  EXPECT_EQ(open.children[2].label, QStringLiteral("Downloads"));
  EXPECT_EQ(root.children[2].label, QStringLiteral("Raycast"));
  EXPECT_EQ(root.children[2].children[0].type, NodeType::Url);
}

TEST(LeaderConfig, AnUnusableFileHasNoRoot) {
  const ConfigParse notJson = parse("{ \"type\": ");
  EXPECT_FALSE(notJson.root.has_value());
  EXPECT_TRUE(notJson.error.startsWith(QStringLiteral("not JSON"))) << notJson.error.toStdString();

  const ConfigParse array = parse("[]");
  EXPECT_FALSE(array.root.has_value());
  EXPECT_EQ(array.error, QStringLiteral("the root is not an object"));

  const ConfigParse notGroup = parse(R"({ "type": "application", "value": "x" })");
  EXPECT_FALSE(notGroup.root.has_value());
  EXPECT_FALSE(notGroup.error.isEmpty());
}

TEST(LeaderConfig, BadNodesAreSkippedWithTheirPath) {
  const ConfigParse result = parse(R"({
    "type": "group",
    "actions": [
      { "type": "application", "value": "no key" },
      { "key": "banana", "type": "application", "value": "x" },
      { "key": "a", "type": "teleport", "value": "x" },
      { "key": "b", "type": "application" },
      "not an object",
      { "key": "c", "type": "group", "actions": [ { "key": "d", "type": "folder" } ] },
      { "key": "e", "type": "folder", "value": "C:\\Temp" }
    ]
  })");
  ASSERT_TRUE(result.root.has_value());
  const QStringList issues = issueTexts(result);
  ASSERT_EQ(issues.size(), 6) << issues.join(u'\n').toStdString();
  EXPECT_EQ(issues[0], QStringLiteral("actions[0]: no key"));
  EXPECT_TRUE(issues[1].startsWith(QStringLiteral("actions[1]: unknown key name 'banana'")));
  EXPECT_EQ(issues[2], QStringLiteral("actions[2]: unknown type 'teleport'"));
  EXPECT_EQ(issues[3], QStringLiteral("actions[3]: application 'b' has no value"));
  EXPECT_EQ(issues[4], QStringLiteral("actions[4]: not an object"));
  EXPECT_EQ(issues[5], QStringLiteral("actions[5].actions[0]: folder 'd' has no value"));
  // The good nodes load: the (now empty) group and the folder.
  ASSERT_EQ(result.root->children.size(), 2u);
  EXPECT_EQ(result.root->children[0].key, QStringLiteral("c"));
  EXPECT_TRUE(result.root->children[0].children.empty());
  EXPECT_EQ(result.root->children[1].key, QStringLiteral("e"));
}

TEST(LeaderConfig, TheFirstOfTwoEqualKeysWins) {
  const ConfigParse result = parse(R"({
    "type": "group",
    "actions": [
      { "key": "s", "type": "application", "value": "Slack" },
      { "key": "s", "type": "application", "value": "Spotify" },
      { "key": "S", "type": "application", "value": "Steam" },
      { "key": "enter", "type": "folder", "value": "C:\\A" },
      { "key": "return", "type": "folder", "value": "C:\\B" }
    ]
  })");
  ASSERT_TRUE(result.root.has_value());
  ASSERT_EQ(result.root->children.size(), 3u);
  EXPECT_EQ(result.root->children[0].value, QStringLiteral("Slack"));
  EXPECT_EQ(result.root->children[1].value, QStringLiteral("Steam"));
  EXPECT_EQ(result.root->children[2].value, QStringLiteral("C:\\A"));
  const QStringList issues = issueTexts(result);
  ASSERT_EQ(issues.size(), 2);
  EXPECT_EQ(issues[0], QStringLiteral("actions[1]: duplicate key 's'; the first one wins"));
  EXPECT_EQ(issues[1], QStringLiteral("actions[4]: duplicate key 'return'; the first one wins"));
}

TEST(LeaderConfig, LaterTypesAreKept) {
  const ConfigParse result = parse(R"({
    "type": "group",
    "actions": [
      { "key": "u", "type": "url", "value": "https://example.com" },
      { "key": "c", "type": "command", "value": "git status" },
      { "key": "b", "type": "waku", "value": "tile layout bsp", "iconPath": "C:\\icons\\bsp.png" }
    ]
  })");
  ASSERT_TRUE(result.root.has_value());
  ASSERT_EQ(result.root->children.size(), 3u);
  EXPECT_EQ(result.root->children[0].type, NodeType::Url);
  EXPECT_EQ(result.root->children[1].type, NodeType::Command);
  EXPECT_EQ(result.root->children[2].type, NodeType::Waku);
  EXPECT_EQ(result.root->children[2].iconPath, QStringLiteral("C:\\icons\\bsp.png"));
}

TEST(LeaderConfig, DisplayLabels) {
  Node node;
  node.key = QStringLiteral("o");
  node.type = NodeType::Group;
  EXPECT_EQ(displayLabel(node), QStringLiteral("o"));
  node.label = QStringLiteral("Open");
  EXPECT_EQ(displayLabel(node), QStringLiteral("Open"));

  node.label.clear();
  node.type = NodeType::Application;
  node.value = QStringLiteral("C:\\Tools\\WT.EXE");
  EXPECT_EQ(displayLabel(node), QStringLiteral("WT"));
  node.value = QStringLiteral("Slack");
  EXPECT_EQ(displayLabel(node), QStringLiteral("Slack"));
  node.type = NodeType::Folder;
  node.value = QStringLiteral("C:\\Users\\me\\Downloads\\");
  EXPECT_EQ(displayLabel(node), QStringLiteral("Downloads"));
  node.type = NodeType::Url;
  EXPECT_EQ(displayLabel(node), QStringLiteral("URL"));
  node.type = NodeType::Command;
  node.value = QStringLiteral("  git status");
  EXPECT_EQ(displayLabel(node), QStringLiteral("git"));
  node.type = NodeType::Waku;
  node.value = QStringLiteral("tile toggle");
  EXPECT_EQ(displayLabel(node), QStringLiteral("tile toggle"));
}

// The sample the repository ships (examples/config/leader.json) loads without an issue.
TEST(LeaderConfig, TheExampleFileLoadsWithoutIssues) {
  QFile file(QStringLiteral(WAKU_EXAMPLES_DIR "/config/leader.json"));
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  const ConfigParse result = parseConfig(file.readAll());
  ASSERT_TRUE(result.root.has_value()) << result.error.toStdString();
  EXPECT_TRUE(result.issues.empty()) << issueTexts(result).join(u'\n').toStdString();
  EXPECT_EQ(result.root->children.size(), 4u);
}

TEST(LeaderConfig, CanonicalKeys) {
  EXPECT_NE(canonicalKey(QStringLiteral("o")), canonicalKey(QStringLiteral("O")));
  EXPECT_EQ(canonicalKey(QStringLiteral("enter")), canonicalKey(QStringLiteral("return")));
  EXPECT_EQ(canonicalKey(QStringLiteral("Esc")), canonicalKey(QStringLiteral("escape")));
  EXPECT_EQ(canonicalKey(QStringLiteral("/")), QStringLiteral("/"));
  EXPECT_EQ(canonicalKey(QString::fromUtf8("\xF0\x9F\x9A\x80")),
            QString::fromUtf8("\xF0\x9F\x9A\x80"));
  EXPECT_FALSE(canonicalKey(QString()).has_value());
  EXPECT_FALSE(canonicalKey(QStringLiteral("banana")).has_value());
  EXPECT_FALSE(canonicalKey(QStringLiteral("ab")).has_value());
}
