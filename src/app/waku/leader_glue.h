#pragma once

// Gives the LeaderKey singleton (features/leader_key) its config home and the app catalogue of
// the engine (AppsService, features/apps). Neither feature may include the other's QML headers
// (rule S2), so the composition root joins them. LeaderKeyService::create reads these defaults
// whenever an engine builds the singleton, the first time and after every reload.

#include <QPointer>
#include <QQmlEngine>
#include <QString>
#include <memory>
#include <optional>

#include "features/apps/qml/apps_service.h"
#include "features/apps/qml/desktop_entry.h"
#include "features/leader_key/leader_system.h"
#include "features/leader_key/qml/leader_key_service.h"

namespace waku::app {

// The leader key's AppDirectory over AppsService. The singleton is looked up on every call, so a
// reload that rebuilds it is followed.
class AppsServiceDirectory final : public leader_key::AppDirectory {
 public:
  explicit AppsServiceDirectory(QQmlEngine* engine) : engine_(engine) {}

  std::optional<leader_key::AppEntry> find(const QString& value) override {
    apps::AppsService* service = this->service();
    if (!service) return std::nullopt;
    apps::DesktopEntry* entry = service->byId(value);
    if (!entry) entry = service->heuristicLookup(value);
    if (!entry) return std::nullopt;
    return leader_key::AppEntry{entry->id(), entry->name(), entry->startupClass(),
                                entry->isStoreApp()};
  }

  bool launch(const QString& id) override {
    apps::AppsService* service = this->service();
    return service && service->launch(id);
  }

 private:
  apps::AppsService* service() {
    if (!engine_) return nullptr;
    return engine_->singletonInstance<apps::AppsService*>(QStringLiteral("waku.services"),
                                                          QStringLiteral("AppsService"));
  }

  QPointer<QQmlEngine> engine_;
};

inline void connectLeaderKey(const QString& configHome) {
  leader_key::LeaderKeyService::Defaults defaults;
  defaults.configHome = configHome;
  defaults.apps = [](QQmlEngine* engine) -> std::shared_ptr<leader_key::AppDirectory> {
    if (!engine) return nullptr;
    return std::make_shared<AppsServiceDirectory>(engine);
  };
  leader_key::LeaderKeyService::setDefaults(std::move(defaults));
}

}  // namespace waku::app
