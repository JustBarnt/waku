#include "features/leader_key/leader_actions.h"

#include <QDir>
#include <QFileInfo>

#include "kernel/win32/environment.h"

namespace waku::leader_key {
namespace {

bool isPath(const QString& value) {
  return value.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) ||
         value.contains(QLatin1Char('\\')) || value.contains(QLatin1Char('/'));
}

QString withExe(const QString& name) {
  return name.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) ? name
                                                                   : name + QStringLiteral(".exe");
}

ActionResult ok() { return {true, QString()}; }
ActionResult fail(const QString& reason) { return {false, reason}; }

ActionResult runApplication(const QString& value, LeaderSystem& system, AppDirectory* apps) {
  if (isPath(value)) {
    const QString path = expandPath(value);
    if (system.raiseAppWindow(QFileInfo(path).fileName())) return ok();
    return system.open(path) ? ok() : fail(QStringLiteral("cannot start %1").arg(path));
  }
  if (apps) {
    if (const std::optional<AppEntry> app = apps->find(value)) {
      if (!app->storeApp && !app->startupClass.isEmpty() &&
          system.raiseAppWindow(withExe(app->startupClass))) {
        return ok();
      }
      return apps->launch(app->id) ? ok() : fail(QStringLiteral("cannot start %1").arg(app->name));
    }
  }
  if (system.raiseAppWindow(withExe(value))) return ok();
  return system.open(value) ? ok() : fail(QStringLiteral("no app named %1").arg(value));
}

}  // namespace

QString expandPath(const QString& path) {
  QString expanded = kernel::expandEnvironment(path.trimmed());
  if (expanded == QLatin1String("~") || expanded.startsWith(QLatin1String("~\\")) ||
      expanded.startsWith(QLatin1String("~/"))) {
    expanded = QDir::homePath() + expanded.mid(1);
  }
  return QDir::toNativeSeparators(expanded);
}

std::optional<AppEntry> appFor(const Node& node, AppDirectory* apps) {
  if (node.type != NodeType::Application || !apps || isPath(node.value)) return std::nullopt;
  return apps->find(node.value);
}

ActionResult runAction(const Node& node, LeaderSystem& system, AppDirectory* apps) {
  switch (node.type) {
    case NodeType::Application:
      return runApplication(node.value, system, apps);
    case NodeType::Folder: {
      const QString path = expandPath(node.value);
      if (!QFileInfo(path).isDir()) return fail(QStringLiteral("no folder %1").arg(path));
      return system.open(path) ? ok() : fail(QStringLiteral("cannot open %1").arg(path));
    }
    case NodeType::Url:
    case NodeType::Command:
    case NodeType::Waku:
      return fail(QStringLiteral("%1 entries are not supported yet").arg(typeName(node.type)));
    case NodeType::Group:
      return fail(QStringLiteral("a group is not an action"));
  }
  return fail(QStringLiteral("unknown entry"));
}

}  // namespace waku::leader_key
