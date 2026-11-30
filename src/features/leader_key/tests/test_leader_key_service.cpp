// The LeaderKey singleton with a leader.json in a temporary folder, a fake system and a fake app
// catalogue: nothing is moved, started or focused on the machine.
#include <gtest/gtest.h>

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QVariantMap>
#include <memory>
#include <type_traits>

#include "features/leader_key/qml/leader_key_service.h"
#include "features/leader_key/testing/leader_fakes.h"

using namespace waku::leader_key;

namespace {

constexpr char kConfig[] = R"({
  "type": "group",
  "actions": [
    { "key": "s", "type": "application", "value": "Slack" },
    { "key": "d", "type": "folder", "value": "DOWNLOADS", "label": "Downloads" },
    { "key": "x", "type": "application", "value": "nothing-here" },
    {
      "key": "o", "type": "group", "label": "Open",
      "actions": [ { "key": "t", "type": "application", "value": "wt" } ]
    }
  ]
})";

struct Rig {
  QTemporaryDir home;
  QTemporaryDir downloads;
  std::shared_ptr<FakeLeaderSystem> system = std::make_shared<FakeLeaderSystem>();
  std::shared_ptr<FakeAppDirectory> apps = std::make_shared<FakeAppDirectory>();
  std::unique_ptr<LeaderKeyService> service;

  explicit Rig(const QByteArray& config = QByteArray(kConfig)) {
    write(QByteArray(config).replace("DOWNLOADS",
                                     QDir::toNativeSeparators(downloads.path())
                                         .replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
                                         .toUtf8()));
    apps->apps = {
        {QStringLiteral("Slack/Slack"), QStringLiteral("Slack"), QStringLiteral("slack"), false}};
    system->refused << QStringLiteral("nothing-here");
    system->screens.insert(0x100, QStringLiteral("\\\\.\\DISPLAY2"));
    LeaderKeyService::Deps deps;
    deps.system = system;
    deps.apps = apps;
    deps.configHome = home.path();
    service = std::make_unique<LeaderKeyService>(deps);
  }

  void write(const QByteArray& text) {
    QFile file(home.filePath(QStringLiteral("leader.json")));
    ASSERT_TRUE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(text);
  }

  QStringList keys() const {
    QStringList list;
    for (const QVariant& item : service->items()) list << item.toMap().value("key").toString();
    return list;
  }
  QVariantMap item(const QString& key) const {
    for (const QVariant& item : service->items()) {
      if (item.toMap().value("key").toString() == key) return item.toMap();
    }
    return {};
  }
};

}  // namespace

// Qt would build the singleton with a default constructor instead of create(engine), and the app
// catalogue (which needs the engine) would never be wired.
static_assert(!std::is_default_constructible_v<LeaderKeyService>,
              "LeaderKeyService must be built by create(), not a default constructor");

TEST(LeaderKeyService, LoadsLeaderJsonAndListsTheRoot) {
  Rig rig;
  EXPECT_TRUE(rig.service->error().isEmpty()) << rig.service->error().toStdString();
  EXPECT_TRUE(rig.service->configPath().endsWith(QStringLiteral("leader.json")));
  EXPECT_EQ(rig.keys(), (QStringList{"s", "d", "x", "o"}));
  // An application takes the catalogue's name and id when the file has no label.
  EXPECT_EQ(rig.item("s").value("label").toString(), QStringLiteral("Slack"));
  EXPECT_EQ(rig.item("s").value("appId").toString(), QStringLiteral("Slack/Slack"));
  EXPECT_EQ(rig.item("o").value("isGroup").toBool(), true);
  EXPECT_EQ(rig.item("o").value("count").toInt(), 1);
  EXPECT_EQ(rig.item("d").value("type").toString(), QStringLiteral("folder"));
}

TEST(LeaderKeyService, OpenRecordsTheWindowInFrontAndItsScreen) {
  Rig rig;
  QSignalSpy active(rig.service.get(), &LeaderKeyService::activeChanged);
  rig.service->open();
  EXPECT_TRUE(rig.service->active());
  EXPECT_EQ(active.count(), 1);
  EXPECT_EQ(rig.service->screenName(), QStringLiteral("\\\\.\\DISPLAY2"));
  // Opened again: back at the root, still open.
  rig.service->press(QStringLiteral("o"));
  rig.service->open();
  EXPECT_TRUE(rig.service->active());
  EXPECT_TRUE(rig.service->path().isEmpty());
}

TEST(LeaderKeyService, AGroupIsEnteredAndAnActionRunsAfterClosing) {
  Rig rig;
  QSignalSpy ran(rig.service.get(), &LeaderKeyService::ran);
  rig.service->open();
  rig.service->press(QStringLiteral("o"));
  ASSERT_EQ(rig.service->path().size(), 1);
  EXPECT_EQ(rig.service->path()[0].toMap().value("label").toString(), QStringLiteral("Open"));
  EXPECT_EQ(rig.keys(), QStringList{"t"});
  rig.service->press(QStringLiteral("t"));
  EXPECT_FALSE(rig.service->active());
  ASSERT_EQ(ran.count(), 1);
  EXPECT_EQ(ran.at(0).at(0).toString(), QStringLiteral("wt"));
  EXPECT_EQ(rig.system->opened, QStringList{"wt"});
  // A started app gets the focus: the window that was in front is not focused again.
  EXPECT_TRUE(rig.system->focused.empty());
}

TEST(LeaderKeyService, AFailedActionGivesTheFocusBack) {
  Rig rig;
  QSignalSpy failed(rig.service.get(), &LeaderKeyService::failed);
  rig.service->open();
  rig.service->press(QStringLiteral("x"));
  EXPECT_FALSE(rig.service->active());
  ASSERT_EQ(failed.count(), 1);
  EXPECT_EQ(failed.at(0).at(1).toString(), QStringLiteral("no app named nothing-here"));
  EXPECT_EQ(rig.system->focused, std::vector<std::uintptr_t>{0x100});
}

TEST(LeaderKeyService, AnUnknownKeyIsRejectedAndTheOverlayStays) {
  Rig rig;
  QSignalSpy rejected(rig.service.get(), &LeaderKeyService::rejected);
  rig.service->open();
  rig.service->press(QStringLiteral("q"));
  EXPECT_TRUE(rig.service->active());
  ASSERT_EQ(rejected.count(), 1);
  EXPECT_EQ(rejected.at(0).at(0).toString(), QStringLiteral("q"));
}

// Seen live: Shift pressed on its way to a capital arrived as a key with no text and was rejected.
TEST(LeaderKeyService, AModifierAloneIsNeitherAKeyNorARejection) {
  Rig rig;
  QSignalSpy rejected(rig.service.get(), &LeaderKeyService::rejected);
  rig.service->open();
  for (int key : {int(Qt::Key_Shift), int(Qt::Key_Control), int(Qt::Key_Alt), int(Qt::Key_Meta),
                  int(Qt::Key_AltGr), int(Qt::Key_CapsLock)}) {
    rig.service->press(QString(), key, 0x2A, 0);
  }
  EXPECT_EQ(rejected.count(), 0);
  EXPECT_TRUE(rig.service->active());
  // A real unknown key still is.
  rig.service->press(QStringLiteral("E"), Qt::Key_E, 0x12, Qt::ShiftModifier);
  EXPECT_EQ(rejected.count(), 1);
}

TEST(LeaderKeyService, BackCancelAndDismiss) {
  Rig rig;
  rig.service->open();
  rig.service->press(QStringLiteral("o"));
  rig.service->back();  // up to the root
  EXPECT_TRUE(rig.service->active());
  EXPECT_TRUE(rig.service->path().isEmpty());
  rig.service->back();  // at the root: closes and gives the focus back
  EXPECT_FALSE(rig.service->active());
  EXPECT_EQ(rig.system->focused, std::vector<std::uintptr_t>{0x100});

  rig.service->open();
  rig.service->cancel();
  EXPECT_EQ(rig.system->focused.size(), 2u);

  rig.service->open();
  rig.service->dismiss();  // the focus went elsewhere: leave it there
  EXPECT_FALSE(rig.service->active());
  EXPECT_EQ(rig.system->focused.size(), 2u);
}

TEST(LeaderKeyService, ToggleOpensAndCancels) {
  Rig rig;
  rig.service->toggle();
  EXPECT_TRUE(rig.service->active());
  rig.service->toggle();
  EXPECT_FALSE(rig.service->active());
  EXPECT_EQ(rig.system->focused.size(), 1u);
}

TEST(LeaderKeyService, KeysWithoutMatchingTextFallBack) {
  Rig rig(QByteArray(R"({ "type": "group", "actions": [
      { "key": "left", "type": "group", "actions": [] },
      { "key": "o", "type": "group", "label": "Open", "actions": [] } ] })"));
  rig.service->open();
  // An arrow types no text: its Qt key gives the name.
  rig.service->press(QString(), Qt::Key_Left);
  EXPECT_EQ(rig.service->path().size(), 1);
  rig.service->back();
  // The O key on a Russian layout types "щ"; its scan code still says O.
  rig.system->letters.insert(0x18, QStringLiteral("o"));
  rig.service->press(QString::fromUtf8("\xD1\x89"), 0, 0x18, 0);
  ASSERT_EQ(rig.service->path().size(), 1);
  EXPECT_EQ(rig.service->path()[0].toMap().value("label").toString(), QStringLiteral("Open"));
}

TEST(LeaderKeyService, AMissingFileIsAnEmptyTreeWithAnError) {
  QTemporaryDir home;
  LeaderKeyService::Deps deps;
  deps.system = std::make_shared<FakeLeaderSystem>();
  deps.configHome = home.path();
  LeaderKeyService service(deps);
  EXPECT_TRUE(service.error().startsWith(QStringLiteral("no leader.json")))
      << service.error().toStdString();
  EXPECT_TRUE(service.items().isEmpty());
  service.open();
  EXPECT_TRUE(service.active());
}

TEST(LeaderKeyService, ABadFileNeverReplacesAGoodOne) {
  Rig rig;
  rig.write("{ not json");
  rig.service->reload();
  EXPECT_TRUE(rig.service->error().startsWith(QStringLiteral("not JSON")));
  EXPECT_EQ(rig.keys().size(), 4);
  // Fixed again: loads, and the error is gone.
  rig.write(R"({ "type": "group", "actions": [ { "key": "z", "type": "folder", "value": "C:\\" },
                 { "key": "y" } ] })");
  rig.service->reload();
  EXPECT_TRUE(rig.service->error().isEmpty());
  EXPECT_EQ(rig.keys(), QStringList{"z"});
  EXPECT_EQ(rig.service->issues(), QStringList{"actions[1]: no type"});
}

TEST(LeaderKeyService, AReloadWhileOpenAppliesWhenItCloses) {
  Rig rig;
  rig.service->open();
  rig.service->press(QStringLiteral("o"));
  rig.write(
      R"({ "type": "group", "actions": [ { "key": "z", "type": "folder", "value": "C:\\" } ] })");
  rig.service->reload();
  // Still the old tree, still in the group.
  EXPECT_EQ(rig.keys(), QStringList{"t"});
  rig.service->cancel();
  EXPECT_EQ(rig.keys(), QStringList{"z"});
}
