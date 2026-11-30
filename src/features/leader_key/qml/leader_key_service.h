#pragma once

#include <QtQml/qqmlregistration.h>

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <functional>
#include <memory>

#include "features/leader_key/leader_config.h"
#include "features/leader_key/leader_navigator.h"
#include "features/leader_key/leader_system.h"
#include "kernel/qt/sealed_singleton.h"

class QJSEngine;
class QQmlEngine;

namespace waku::kernel {
class ConfigWatcher;
}

namespace waku::leader_key {

// The leader key as a QML singleton (`import waku.services`, `LeaderKey`): the key tree of
// leader.json, where the user is in it, and running the entries. The overlay is the shell's; it
// binds to `active`, `items`, `path` and `screenName` and calls toggle(), press(), back(),
// cancel() and dismiss(). See design.md.
//
//   active       true from open() until the overlay must go
//   items        the entries of the current group: {key, label, type, isGroup, count, value, appId}
//                (appId: the catalogue id of an application, for image://appicon/<appId>)
//   path         the groups entered, root excluded: [{key, label}] (breadcrumbs)
//   screenName   QScreen::name() of the monitor of the window that was in front, else the one under
//                the cursor
//   configPath   leader.json in the config home; error: why the last load failed ("" when it did
//                not); issues: the skipped entries ("actions[2]: no key")
//
// leader.json is read at the start and again on every save (a debounced watch); a file that cannot
// be read or is not a usable tree keeps the previous one. A reload while the overlay is open
// applies when it closes. The config home and the app catalogue come from the composition root
// (setDefaults, src/app/waku/leader_glue.h); without them it is $WAKU_CONFIG_HOME or
// ~/.config/waku and no catalogue.
//
// Threads: GUI thread only. Machine access goes through LeaderSystem, inert unless
// kernel::liveDesktop("leader").
class LeaderKeyService : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(LeaderKey)
  QML_SINGLETON
  QML_EXTENDED(waku::kernel::SealedSingleton)
  Q_PROPERTY(bool active READ active NOTIFY activeChanged FINAL)
  Q_PROPERTY(QVariantList items READ items NOTIFY stateChanged FINAL)
  Q_PROPERTY(QVariantList path READ path NOTIFY stateChanged FINAL)
  Q_PROPERTY(QString screenName READ screenName NOTIFY screenNameChanged FINAL)
  Q_PROPERTY(QString configPath READ configPath NOTIFY configChanged FINAL)
  Q_PROPERTY(QString error READ error NOTIFY configChanged FINAL)
  Q_PROPERTY(QStringList issues READ issues NOTIFY configChanged FINAL)

 public:
  struct Deps {
    std::shared_ptr<LeaderSystem> system;  // null: inert (nothing is read, moved or started)
    std::shared_ptr<AppDirectory> apps;    // null: no catalogue
    QString configHome;                    // "": $WAKU_CONFIG_HOME, else ~/.config/waku
    bool watch = false;                    // reload on save
  };
  // What the composition root sets before the shell loads; create() reads it.
  struct Defaults {
    QString configHome;
    std::function<std::shared_ptr<AppDirectory>(QQmlEngine*)> apps;
  };

  // Deliberately not default-constructible: Qt builds a QML singleton with its default constructor
  // when it has one and never calls create(), and only create() knows the engine the app catalogue
  // comes from. Seen live: every app icon was missing.
  explicit LeaderKeyService(QObject* parent);
  explicit LeaderKeyService(Deps deps, QObject* parent = nullptr);
  ~LeaderKeyService() override;

  static LeaderKeyService* create(QQmlEngine* engine, QJSEngine*);
  static void setDefaults(Defaults defaults);

  bool active() const { return active_; }
  QVariantList items() const;
  QVariantList path() const;
  QString screenName() const { return screenName_; }
  QString configPath() const { return configPath_; }
  QString error() const { return error_; }
  QStringList issues() const { return issues_; }

  // Records the window in front, starts at the root and sets `active`. While open: back to the
  // root.
  Q_INVOKABLE void open();
  // open() when closed, cancel() when open (the leader key pressed again).
  Q_INVOKABLE void toggle();
  // A key of the overlay. `text` is what it typed (event.text); `key` (event.key), `scanCode`
  // (event.nativeScanCode) and `modifiers` (event.modifiers) serve the fallback when the text
  // matches nothing: the key's name, or the letter of the key on a non-Latin layout.
  Q_INVOKABLE void press(const QString& text, int key = 0, unsigned scanCode = 0,
                         int modifiers = 0);
  // Up one group; at the root, cancel().
  Q_INVOKABLE void back();
  // Closes and gives the focus back to the window that was in front.
  Q_INVOKABLE void cancel();
  // Closes without touching the focus (the overlay lost it to another window).
  Q_INVOKABLE void dismiss();
  // Reads leader.json now (also while open: then it applies when the overlay closes).
  Q_INVOKABLE void reload();

 signals:
  void activeChanged();
  void stateChanged();
  void screenNameChanged();
  void configChanged();
  // A key no entry of the current group has.
  void rejected(const QString& text);
  // An entry ran.
  void ran(const QString& label);
  // An entry could not run; the focus went back to the window that was in front.
  void failed(const QString& label, const QString& reason);

 private:
  void close(bool restoreFocus);
  void load(bool force);
  void setConfigHome(const QString& home);
  QString labelFor(const Node& node) const;

  Deps deps_;
  Navigator navigator_;
  std::shared_ptr<const Node> root_;
  std::unique_ptr<kernel::ConfigWatcher> watcher_;
  QByteArray lastText_;
  bool loadedOnce_ = false;
  bool pendingReload_ = false;
  bool active_ = false;
  std::uintptr_t recorded_ = 0;
  QString screenName_;
  QString configPath_;
  QString error_;
  QStringList issues_;
};

}  // namespace waku::leader_key
