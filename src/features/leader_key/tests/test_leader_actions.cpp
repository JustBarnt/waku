#include <gtest/gtest.h>

#include <QDir>
#include <QTemporaryDir>

#include "features/leader_key/leader_actions.h"
#include "features/leader_key/testing/leader_fakes.h"

using namespace waku::leader_key;

namespace {

Node action(NodeType type, const QString& value) {
  Node node;
  node.key = QStringLiteral("x");
  node.type = type;
  node.value = value;
  return node;
}

AppEntry slack() {
  return {QStringLiteral("Slack Technologies/Slack"), QStringLiteral("Slack"),
          QStringLiteral("slack"), false};
}

AppEntry terminal() {
  return {QStringLiteral("Microsoft.WindowsTerminal_8wekyb3d8bbwe!App"),
          QStringLiteral("Windows Terminal"), QString(), true};
}

}  // namespace

TEST(LeaderActions, ARunningShortcutAppIsRaisedNotStartedAgain) {
  FakeLeaderSystem system;
  FakeAppDirectory apps;
  apps.apps = {slack()};
  system.running << QStringLiteral("slack.exe");
  const ActionResult result = runAction(action(NodeType::Application, "Slack"), system, &apps);
  EXPECT_TRUE(result.ok);
  EXPECT_EQ(system.raised, QStringList{QStringLiteral("slack.exe")});
  EXPECT_TRUE(apps.launched.isEmpty());
}

TEST(LeaderActions, AShortcutAppWithoutAWindowIsLaunched) {
  FakeLeaderSystem system;
  FakeAppDirectory apps;
  apps.apps = {slack()};
  EXPECT_TRUE(runAction(action(NodeType::Application, "Slack"), system, &apps).ok);
  EXPECT_EQ(apps.launched, QStringList{slack().id});
}

TEST(LeaderActions, AStoreAppIsAlwaysLaunchedWhichRaisesARunningOne) {
  FakeLeaderSystem system;
  FakeAppDirectory apps;
  apps.apps = {terminal()};
  EXPECT_TRUE(runAction(action(NodeType::Application, "Windows Terminal"), system, &apps).ok);
  EXPECT_TRUE(system.raised.isEmpty());
  EXPECT_EQ(apps.launched, QStringList{terminal().id});
}

TEST(LeaderActions, AnExePathIsRaisedByItsFileNameElseOpened) {
  FakeLeaderSystem system;
  const QString path = QStringLiteral("C:\\Tools\\WezTerm\\wezterm-gui.exe");
  system.running << QStringLiteral("wezterm-gui.exe");
  EXPECT_TRUE(runAction(action(NodeType::Application, path), system, nullptr).ok);
  EXPECT_TRUE(system.opened.isEmpty());

  system.running.clear();
  EXPECT_TRUE(runAction(action(NodeType::Application, path), system, nullptr).ok);
  EXPECT_EQ(system.opened, QStringList{path});
}

TEST(LeaderActions, ANameOutsideTheCatalogueIsRaisedElseOpenedByTheShell) {
  FakeLeaderSystem system;
  FakeAppDirectory apps;
  EXPECT_TRUE(runAction(action(NodeType::Application, "wt"), system, &apps).ok);
  EXPECT_EQ(system.raised, QStringList{QStringLiteral("wt.exe")});
  EXPECT_EQ(system.opened, QStringList{QStringLiteral("wt")});

  system.refused << QStringLiteral("nothing-here");
  const ActionResult missing =
      runAction(action(NodeType::Application, "nothing-here"), system, &apps);
  EXPECT_FALSE(missing.ok);
  EXPECT_EQ(missing.reason, QStringLiteral("no app named nothing-here"));
}

TEST(LeaderActions, AFailedLaunchSaysSo) {
  FakeLeaderSystem system;
  FakeAppDirectory apps;
  apps.apps = {slack()};
  apps.failing = true;
  const ActionResult result = runAction(action(NodeType::Application, "Slack"), system, &apps);
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.reason, QStringLiteral("cannot start Slack"));
}

TEST(LeaderActions, AFolderOpensWhenItExists) {
  QTemporaryDir dir;
  ASSERT_TRUE(dir.isValid());
  FakeLeaderSystem system;
  const QString path = QDir::toNativeSeparators(dir.path());
  EXPECT_TRUE(runAction(action(NodeType::Folder, path), system, nullptr).ok);
  EXPECT_EQ(system.opened, QStringList{path});

  const ActionResult missing =
      runAction(action(NodeType::Folder, path + QStringLiteral("\\missing")), system, nullptr);
  EXPECT_FALSE(missing.ok);
  EXPECT_TRUE(missing.reason.startsWith(QStringLiteral("no folder")))
      << missing.reason.toStdString();
  EXPECT_EQ(system.opened.size(), 1);
}

TEST(LeaderActions, AUrlOpensWithTheHandlerOfItsScheme) {
  FakeLeaderSystem system;
  EXPECT_TRUE(runAction(action(NodeType::Url, "https://github.com"), system, nullptr).ok);
  EXPECT_TRUE(runAction(action(NodeType::Url, " steam://open/friends "), system, nullptr).ok);
  EXPECT_TRUE(runAction(action(NodeType::Url, "mailto:someone@example.com"), system, nullptr).ok);
  EXPECT_EQ(system.opened, (QStringList{QStringLiteral("https://github.com"),
                                        QStringLiteral("steam://open/friends"),
                                        QStringLiteral("mailto:someone@example.com")}));
}

TEST(LeaderActions, AValueWithoutASchemeIsNotAUrl) {
  FakeLeaderSystem system;
  // A drive letter is not a scheme: "C:\..." is a path, even though it parses with the scheme "c".
  for (const char* value : {"github.com", "C:\\Users", "", "   "}) {
    const ActionResult result = runAction(action(NodeType::Url, value), system, nullptr);
    EXPECT_FALSE(result.ok) << value;
    EXPECT_TRUE(result.reason.startsWith(QStringLiteral("not a URL")))
        << result.reason.toStdString();
  }
  EXPECT_TRUE(system.opened.isEmpty());
}

TEST(LeaderActions, AUrlTheShellRefusesSaysSo) {
  FakeLeaderSystem system;
  system.refused << QStringLiteral("nothing://here");
  const ActionResult result = runAction(action(NodeType::Url, "nothing://here"), system, nullptr);
  EXPECT_FALSE(result.ok);
  EXPECT_EQ(result.reason, QStringLiteral("cannot open nothing://here"));
}

TEST(LeaderActions, LaterTypesAreNotRunYet) {
  FakeLeaderSystem system;
  for (NodeType type : {NodeType::Command, NodeType::Waku}) {
    const ActionResult result = runAction(action(type, "x"), system, nullptr);
    EXPECT_FALSE(result.ok);
    EXPECT_TRUE(result.reason.endsWith(QStringLiteral("not supported yet")));
  }
  EXPECT_TRUE(system.opened.isEmpty());
}

TEST(LeaderActions, PathsExpandTheHomeAndVariables) {
  EXPECT_EQ(expandPath(QStringLiteral("~\\Downloads")),
            QDir::toNativeSeparators(QDir::homePath() + QStringLiteral("/Downloads")));
  EXPECT_EQ(expandPath(QStringLiteral("~")), QDir::toNativeSeparators(QDir::homePath()));
  qputenv("WAKU_LEADER_TEST", "C:\\Somewhere");
  EXPECT_EQ(expandPath(QStringLiteral("%WAKU_LEADER_TEST%\\x")),
            QStringLiteral("C:\\Somewhere\\x"));
  qunsetenv("WAKU_LEADER_TEST");
  EXPECT_EQ(expandPath(QStringLiteral("C:/a/b")), QStringLiteral("C:\\a\\b"));
}
