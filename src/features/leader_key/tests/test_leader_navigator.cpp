#include <gtest/gtest.h>

#include <memory>

#include "features/leader_key/leader_config.h"
#include "features/leader_key/leader_navigator.h"

using namespace waku::leader_key;
using Kind = PressOutcome::Kind;

namespace {

std::shared_ptr<const Node> tree() {
  const ConfigParse result = parseConfig(QByteArray(R"({
    "type": "group",
    "actions": [
      { "key": "t", "type": "application", "value": "Windows Terminal" },
      { "key": "T", "type": "application", "value": "Task Manager" },
      { "key": "space", "type": "folder", "value": "C:\\" },
      { "key": "left", "type": "folder", "value": "C:\\Left" },
      {
        "key": "o", "type": "group", "label": "Open",
        "actions": [
          { "key": "s", "type": "application", "value": "Slack" },
          { "key": "w", "type": "group", "label": "Web",
            "actions": [ { "key": "g", "type": "url", "value": "https://github.com" } ] }
        ]
      }
    ]
  })"));
  EXPECT_TRUE(result.root.has_value()) << result.error.toStdString();
  EXPECT_TRUE(result.issues.empty());
  return std::make_shared<const Node>(result.root.value_or(Node{}));
}

}  // namespace

TEST(LeaderNavigator, EntersGroupsAndReturnsActions) {
  Navigator navigator(tree());
  EXPECT_TRUE(navigator.atRoot());
  EXPECT_EQ(navigator.current().children.size(), 5u);

  const PressOutcome open = navigator.press(QStringLiteral("o"));
  ASSERT_EQ(open.kind, Kind::EnteredGroup);
  EXPECT_EQ(open.node->label, QStringLiteral("Open"));
  EXPECT_EQ(&navigator.current(), open.node);

  const PressOutcome slack = navigator.press(QStringLiteral("s"));
  ASSERT_EQ(slack.kind, Kind::Run);
  EXPECT_EQ(slack.node->value, QStringLiteral("Slack"));
  // Running an action does not move: the overlay closes, and opening it again resets.
  EXPECT_EQ(&navigator.current(), open.node);
}

TEST(LeaderNavigator, PathIsTheBreadcrumbsAndBackGoesUp) {
  Navigator navigator(tree());
  navigator.press(QStringLiteral("o"));
  navigator.press(QStringLiteral("w"));
  ASSERT_EQ(navigator.path().size(), 2u);
  EXPECT_EQ(navigator.path()[0]->label, QStringLiteral("Open"));
  EXPECT_EQ(navigator.path()[1]->label, QStringLiteral("Web"));

  EXPECT_TRUE(navigator.back());
  ASSERT_EQ(navigator.path().size(), 1u);
  EXPECT_TRUE(navigator.back());
  EXPECT_TRUE(navigator.atRoot());
  // At the root back() says so: the caller closes the overlay.
  EXPECT_FALSE(navigator.back());
}

TEST(LeaderNavigator, AnUnknownKeyChangesNothing) {
  Navigator navigator(tree());
  navigator.press(QStringLiteral("o"));
  const PressOutcome outcome = navigator.press(QStringLiteral("x"));
  EXPECT_EQ(outcome.kind, Kind::Rejected);
  EXPECT_EQ(outcome.node, nullptr);
  EXPECT_EQ(navigator.path().size(), 1u);
  EXPECT_EQ(navigator.press(QString()).kind, Kind::Rejected);
}

TEST(LeaderNavigator, CharactersAreCaseSensitive) {
  Navigator navigator(tree());
  EXPECT_EQ(navigator.press(QStringLiteral("t")).node->value, QStringLiteral("Windows Terminal"));
  EXPECT_EQ(navigator.press(QStringLiteral("T")).node->value, QStringLiteral("Task Manager"));
  EXPECT_EQ(navigator.press(QStringLiteral("O")).kind, Kind::Rejected);
}

TEST(LeaderNavigator, BlankTextAndKeyNamesMatchNamedEntries) {
  Navigator navigator(tree());
  // The space bar types " "; the entry is named "space".
  EXPECT_EQ(navigator.press(QStringLiteral(" ")).node->value, QStringLiteral("C:\\"));
  // An arrow types nothing: the shell passes its name.
  EXPECT_EQ(navigator.press(QString(), {QStringLiteral("left")}).node->value,
            QStringLiteral("C:\\Left"));
  EXPECT_EQ(navigator.press(QString(), {QStringLiteral("Left")}).kind, Kind::Run);
}

TEST(LeaderNavigator, TheFallbackCoversANonLatinLayout) {
  Navigator navigator(tree());
  // The O key types "щ" on a Russian layout; its virtual key is still VK_O.
  const PressOutcome outcome =
      navigator.press(QString::fromUtf8("\xD1\x89"), {QStringLiteral("o")});
  ASSERT_EQ(outcome.kind, Kind::EnteredGroup);
  EXPECT_EQ(outcome.node->label, QStringLiteral("Open"));
  // The text is tried first: a match by text wins over the fallback.
  navigator.reset();
  EXPECT_EQ(navigator.press(QStringLiteral("t"), {QStringLiteral("o")}).node->value,
            QStringLiteral("Windows Terminal"));
}

TEST(LeaderNavigator, QtKeysWithoutTextHaveNames) {
  EXPECT_EQ(keyNameForQtKey(Qt::Key_Left), QStringLiteral("left"));
  EXPECT_EQ(keyNameForQtKey(Qt::Key_F5), QStringLiteral("f5"));
  EXPECT_EQ(keyNameForQtKey(Qt::Key_F24), QStringLiteral("f24"));
  EXPECT_EQ(keyNameForQtKey(Qt::Key_Return), QStringLiteral("enter"));
  EXPECT_EQ(keyNameForQtKey(Qt::Key_Enter), QStringLiteral("enter"));
  EXPECT_EQ(keyNameForQtKey(Qt::Key_PageDown), QStringLiteral("pagedown"));
  EXPECT_TRUE(keyNameForQtKey(Qt::Key_A).isEmpty());
  EXPECT_TRUE(keyNameForQtKey(Qt::Key_Escape).isEmpty());  // the shell's: cancel()
  // Every name is one the config accepts.
  for (int key : {int(Qt::Key_Left), int(Qt::Key_F1), int(Qt::Key_Tab), int(Qt::Key_Space),
                  int(Qt::Key_Home), int(Qt::Key_Insert), int(Qt::Key_Delete)}) {
    EXPECT_TRUE(canonicalKey(keyNameForQtKey(key)).has_value()) << key;
  }
}

TEST(LeaderNavigator, ANewTreeStartsAtItsRoot) {
  Navigator navigator(tree());
  navigator.press(QStringLiteral("o"));
  navigator.setRoot(tree());
  EXPECT_TRUE(navigator.atRoot());
  navigator.press(QStringLiteral("o"));
  navigator.reset();
  EXPECT_TRUE(navigator.atRoot());

  navigator.setRoot(nullptr);
  EXPECT_TRUE(navigator.current().children.empty());
  EXPECT_EQ(navigator.press(QStringLiteral("o")).kind, Kind::Rejected);
}
