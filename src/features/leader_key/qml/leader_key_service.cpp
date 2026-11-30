#include "features/leader_key/qml/leader_key_service.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QQmlEngine>
#include <QVariantMap>
#include <exception>

#include "features/leader_key/leader_actions.h"
#include "kernel/qt/config_watcher.h"
#include "kernel/qt/live_desktop.h"

namespace waku::leader_key {
namespace {

LeaderKeyService::Defaults& defaults() {
  static LeaderKeyService::Defaults value;
  return value;
}

QString defaultConfigHome() {
  if (const QString fromEnv = qEnvironmentVariable("WAKU_CONFIG_HOME"); !fromEnv.isEmpty()) {
    return fromEnv;
  }
  return QDir::homePath() + QStringLiteral("/.config/waku");
}

LeaderKeyService::Deps realDeps(QQmlEngine* engine) {
  LeaderKeyService::Deps deps;
  deps.configHome = defaults().configHome;
  if (!kernel::liveDesktop(QStringLiteral("leader"))) return deps;
  deps.system = makeWin32LeaderSystem();
  deps.watch = true;
  if (defaults().apps) deps.apps = defaults().apps(engine);
  return deps;
}

// Exceptions never cross into Qt: every QML entry point runs through this.
template <typename Fn>
void guarded(const char* what, Fn fn) {
  try {
    fn();
  } catch (const std::exception& error) {
    qWarning().noquote() << "LeaderKey:" << what << "failed:" << error.what();
  } catch (...) {
    qWarning().noquote() << "LeaderKey:" << what << "failed";
  }
}

}  // namespace

LeaderKeyService::LeaderKeyService(QObject* parent) : LeaderKeyService(realDeps(nullptr), parent) {}

LeaderKeyService::LeaderKeyService(Deps deps, QObject* parent)
    : QObject(parent), deps_(std::move(deps)) {
  setConfigHome(deps_.configHome.isEmpty() ? defaultConfigHome() : deps_.configHome);
}

LeaderKeyService::~LeaderKeyService() = default;

LeaderKeyService* LeaderKeyService::create(QQmlEngine* engine, QJSEngine*) {
  // The engine owns the returned singleton.
  return new LeaderKeyService(realDeps(engine));
}

void LeaderKeyService::setDefaults(Defaults value) { defaults() = std::move(value); }

void LeaderKeyService::setConfigHome(const QString& home) {
  configPath_ = QDir::toNativeSeparators(QDir(home).filePath(QStringLiteral("leader.json")));
  watcher_.reset();
  if (deps_.watch) {
    watcher_ = std::make_unique<kernel::ConfigWatcher>(configPath_, [this] { reload(); });
  }
  load(true);
}

void LeaderKeyService::load(bool force) {
  if (active_) {
    pendingReload_ = true;
    return;
  }
  QFile file(configPath_);
  if (!file.exists()) {
    error_ = QStringLiteral("no leader.json in %1")
                 .arg(QDir::toNativeSeparators(QFileInfo(configPath_).absolutePath()));
    lastText_.clear();
    if (!loadedOnce_) {
      root_ = std::make_shared<const Node>();
      navigator_.setRoot(root_);
    }
    emit configChanged();
    emit stateChanged();
    return;
  }
  if (!file.open(QIODevice::ReadOnly)) {
    error_ = QStringLiteral("cannot read %1: %2").arg(configPath_, file.errorString());
    lastText_.clear();
    emit configChanged();
    return;
  }
  const QByteArray text = file.readAll();
  if (!force && loadedOnce_ && text == lastText_) return;
  ConfigParse parsed = parseConfig(text);
  if (!parsed.root) {
    // A bad file never replaces a good one.
    error_ = parsed.error;
    lastText_.clear();
    if (!loadedOnce_) {
      root_ = std::make_shared<const Node>();
      navigator_.setRoot(root_);
    }
    qWarning().noquote() << "LeaderKey:" << configPath_ << ":" << error_;
    emit configChanged();
    emit stateChanged();
    return;
  }
  root_ = std::make_shared<const Node>(std::move(*parsed.root));
  navigator_.setRoot(root_);
  lastText_ = text;
  loadedOnce_ = true;
  error_.clear();
  issues_.clear();
  for (const ConfigIssue& issue : parsed.issues) issues_ << issueText(issue);
  for (const QString& issue : issues_) qWarning().noquote() << "LeaderKey: skipped" << issue;
  emit configChanged();
  emit stateChanged();
}

void LeaderKeyService::reload() {
  guarded("reload", [this] { load(false); });
}

QString LeaderKeyService::labelFor(const Node& node) const {
  if (!node.label.trimmed().isEmpty()) return node.label;
  if (const std::optional<AppEntry> app = appFor(node, deps_.apps.get())) {
    if (!app->name.isEmpty()) return app->name;
  }
  return displayLabel(node);
}

QVariantList LeaderKeyService::items() const {
  QVariantList list;
  guarded("items", [&] {
    for (const Node& child : navigator_.current().children) {
      const std::optional<AppEntry> app = appFor(child, deps_.apps.get());
      QVariantMap item;
      item.insert(QStringLiteral("key"), child.key);
      item.insert(QStringLiteral("label"), labelFor(child));
      item.insert(QStringLiteral("type"), typeName(child.type));
      item.insert(QStringLiteral("isGroup"), child.type == NodeType::Group);
      item.insert(QStringLiteral("count"), static_cast<int>(child.children.size()));
      item.insert(QStringLiteral("value"), child.value);
      item.insert(QStringLiteral("appId"), app ? app->id : QString());
      list.append(item);
    }
  });
  return list;
}

QVariantList LeaderKeyService::path() const {
  QVariantList list;
  for (const Node* group : navigator_.path()) {
    QVariantMap crumb;
    crumb.insert(QStringLiteral("key"), group->key);
    crumb.insert(QStringLiteral("label"), labelFor(*group));
    list.append(crumb);
  }
  return list;
}

void LeaderKeyService::open() {
  guarded("open", [this] {
    if (active_) {
      navigator_.reset();
      emit stateChanged();
      return;
    }
    // Before the overlay is shown and takes the focus.
    recorded_ = deps_.system ? deps_.system->foregroundWindow() : 0;
    const QString screen = deps_.system ? deps_.system->screenNameFor(recorded_) : QString();
    if (screen != screenName_) {
      screenName_ = screen;
      emit screenNameChanged();
    }
    navigator_.reset();
    active_ = true;
    emit stateChanged();
    emit activeChanged();
  });
}

void LeaderKeyService::toggle() {
  if (active_) {
    cancel();
  } else {
    open();
  }
}

void LeaderKeyService::close(bool restoreFocus) {
  if (!active_) return;
  active_ = false;
  navigator_.reset();
  emit activeChanged();
  emit stateChanged();
  if (restoreFocus && deps_.system) deps_.system->focusWindow(recorded_);
  if (pendingReload_) {
    pendingReload_ = false;
    load(false);
  }
}

void LeaderKeyService::press(const QString& text, int key, unsigned scanCode, int modifiers) {
  guarded("press", [&] {
    if (!active_) return;
    // Shift on its way to a capital is not a key of the tree: no rejection, no shake.
    if (text.isEmpty() && isModifierQtKey(key)) return;
    QStringList fallbacks;
    if (const QString name = keyNameForQtKey(key); !name.isEmpty()) fallbacks << name;
    if (scanCode != 0 && deps_.system) {
      const bool shift = (modifiers & Qt::ShiftModifier) != 0;
      if (const QString letter = deps_.system->letterForScanCode(scanCode, shift);
          !letter.isEmpty()) {
        fallbacks << letter;
      }
    }
    const PressOutcome outcome = navigator_.press(text, fallbacks);
    switch (outcome.kind) {
      case PressOutcome::Kind::EnteredGroup:
        emit stateChanged();
        return;
      case PressOutcome::Kind::Rejected:
        emit rejected(text);
        return;
      case PressOutcome::Kind::Run:
        break;
    }
    // A copy: closing may apply a pending reload, which replaces the tree the node lives in.
    const Node node = *outcome.node;
    const QString label = labelFor(node);
    close(false);
    const ActionResult result =
        deps_.system ? runAction(node, *deps_.system, deps_.apps.get())
                     : ActionResult{false, QStringLiteral("the desktop is not live")};
    if (result.ok) {
      emit ran(label);
      return;
    }
    qWarning().noquote() << "LeaderKey:" << label << ":" << result.reason;
    if (deps_.system) deps_.system->focusWindow(recorded_);
    emit failed(label, result.reason);
  });
}

void LeaderKeyService::back() {
  guarded("back", [this] {
    if (!active_) return;
    if (navigator_.back()) {
      emit stateChanged();
    } else {
      close(true);
    }
  });
}

void LeaderKeyService::cancel() {
  guarded("cancel", [this] { close(true); });
}

void LeaderKeyService::dismiss() {
  guarded("dismiss", [this] { close(false); });
}

}  // namespace waku::leader_key
