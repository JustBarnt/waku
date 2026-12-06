#include "features/leader_key/leader_actions.h"

#include <QDir>
#include <QFileInfo>
#include <QUrl>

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

// A URL has a scheme of two or more characters: "https://...", "steam://open/friends",
// "mailto:a@b". One letter is a drive ("C:\folder" parses with the scheme "c"), not a URL.
bool isUrl(const QString& value) {
  const QUrl url(value, QUrl::StrictMode);
  return url.isValid() && url.scheme().size() >= 2;
}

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
    case NodeType::Url: {
      const QString url = node.value.trimmed();
      if (!isUrl(url)) return fail(QStringLiteral("not a URL: %1").arg(url));
      // The shell opens it with the handler its scheme is registered to (a browser, Steam ...).
      return system.open(url) ? ok() : fail(QStringLiteral("cannot open %1").arg(url));
    }
    case NodeType::Command:
    case NodeType::Waku:
      return fail(QStringLiteral("%1 entries are not supported yet").arg(typeName(node.type)));
    case NodeType::Group:
      return fail(QStringLiteral("a group is not an action"));
  }
  return fail(QStringLiteral("unknown entry"));
}

}  // namespace waku::leader_key
