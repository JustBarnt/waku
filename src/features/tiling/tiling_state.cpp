#include "features/tiling/tiling_state.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <algorithm>
#include <set>

#include "kernel/qt/process_names.h"

namespace waku::tiling {

namespace {

// HWNDs and the logon time go out as decimal strings: a JSON number is a double, and a 64-bit
// value above 2^53 would lose its low bits.
QString idText(std::uint64_t id) { return QString::number(id); }

std::optional<std::uint64_t> parseId(const QJsonValue& value) {
  if (!value.isString()) return std::nullopt;
  bool ok = false;
  const qulonglong id = value.toString().toULongLong(&ok);
  if (!ok) return std::nullopt;
  return static_cast<std::uint64_t>(id);
}

QJsonArray rectJson(const QRect& rect) {
  return QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()};
}

std::optional<QRect> parseRect(const QJsonValue& value) {
  if (!value.isArray()) return std::nullopt;
  const QJsonArray parts = value.toArray();
  if (parts.size() != 4) return std::nullopt;
  int numbers[4] = {};
  for (qsizetype i = 0; i < 4; ++i) {
    const QJsonValue part = parts.at(i);
    if (!part.isDouble()) return std::nullopt;
    numbers[i] = part.toInt();
  }
  return QRect(numbers[0], numbers[1], numbers[2], numbers[3]);
}

QJsonObject viewJson(const WorkspaceView& view) {
  QJsonObject out;
  if (view.ratio) out.insert(QStringLiteral("ratio"), *view.ratio);
  if (view.flipHorizontal) out.insert(QStringLiteral("flipHorizontal"), true);
  if (view.flipVertical) out.insert(QStringLiteral("flipVertical"), true);
  if (view.monocle != 0) out.insert(QStringLiteral("monocle"), idText(view.monocle));
  if (!view.weights.empty()) {
    QJsonObject weights;
    for (const auto& [hwnd, weight] : view.weights) weights.insert(idText(hwnd), weight);
    out.insert(QStringLiteral("weights"), weights);
  }
  return out;
}

// Removes the windows that `keep` rejects from the slots; empty slots go. A stack's top stays on
// its window; when that window is left out, the next one down shows, else the last, as
// TilingModel::remove does.
std::vector<SavedSlot> keptSlots(const std::vector<Slot>& list,
                                 const std::function<bool(WindowId)>& keep) {
  std::vector<SavedSlot> out;
  for (const Slot& slot : list) {
    SavedSlot saved;
    size_t keptBeforeTop = 0;
    for (size_t i = 0; i < slot.windows.size(); ++i) {
      if (!keep(slot.windows[i])) continue;
      if (i < slot.top) ++keptBeforeTop;
      saved.windows.push_back(slot.windows[i]);
    }
    if (saved.windows.empty()) continue;
    // Kept or not, the old top's place in the kept list is `keptBeforeTop`: it is the top itself,
    // or the first window after it.
    saved.top = std::min(keptBeforeTop, saved.windows.size() - 1);
    out.push_back(std::move(saved));
  }
  return out;
}

class Reader {
 public:
  explicit Reader(QString* error) : error_(error) {}

  bool fail(const QString& why) {
    if (error_ && error_->isEmpty()) *error_ = why;
    return false;
  }

  std::optional<TilingState> read(const QJsonObject& root) {
    TilingState state;
    const QJsonValue version = root.value(QStringLiteral("version"));
    if (!version.isDouble() || version.toInt() != kTilingStateVersion) {
      fail(QStringLiteral("unknown version"));
      return std::nullopt;
    }
    state.version = kTilingStateVersion;
    const std::optional<std::uint64_t> logon = parseId(root.value(QStringLiteral("logonTime")));
    if (!logon) {
      fail(QStringLiteral("no logon time"));
      return std::nullopt;
    }
    state.logonTime = static_cast<std::int64_t>(*logon);
    state.paused = root.value(QStringLiteral("paused")).toBool(false);
    if (!readWindows(root.value(QStringLiteral("windows")), state) ||
        !readWorkspaces(root.value(QStringLiteral("workspaces")), state) ||
        !readFloating(root.value(QStringLiteral("floating")), state)) {
      return std::nullopt;
    }
    return state;
  }

 private:
  bool known(WindowId hwnd) const { return listed_.count(hwnd) != 0; }

  std::optional<WindowId> windowRef(const QJsonValue& value) {
    const std::optional<std::uint64_t> id = parseId(value);
    if (!id || *id == 0) {
      fail(QStringLiteral("a window id is not a number"));
      return std::nullopt;
    }
    if (!known(static_cast<WindowId>(*id))) {
      fail(QStringLiteral("names window %1, which it does not list").arg(*id));
      return std::nullopt;
    }
    return static_cast<WindowId>(*id);
  }

  bool readWindows(const QJsonValue& value, TilingState& state) {
    if (!value.isArray()) return fail(QStringLiteral("no window list"));
    for (const QJsonValue& entry : value.toArray()) {
      const QJsonObject object = entry.toObject();
      const std::optional<std::uint64_t> id = parseId(object.value(QStringLiteral("hwnd")));
      const QJsonValue pid = object.value(QStringLiteral("pid"));
      if (!id || *id == 0 || !pid.isDouble()) return fail(QStringLiteral("a broken window entry"));
      SavedWindow window;
      window.hwnd = static_cast<WindowId>(*id);
      window.pid = static_cast<quint32>(pid.toDouble());
      window.exe = object.value(QStringLiteral("exe")).toString();
      if (object.contains(QStringLiteral("floatRect"))) {
        window.floatRect = parseRect(object.value(QStringLiteral("floatRect")));
        if (!window.floatRect) return fail(QStringLiteral("a broken float size"));
      }
      if (!listed_.insert(window.hwnd).second) return fail(QStringLiteral("a window twice"));
      state.windows.push_back(std::move(window));
    }
    return true;
  }

  bool readView(const QJsonObject& object, WorkspaceView& view) {
    const QJsonValue ratio = object.value(QStringLiteral("ratio"));
    if (ratio.isDouble()) view.ratio = ratio.toDouble();
    view.flipHorizontal = object.value(QStringLiteral("flipHorizontal")).toBool(false);
    view.flipVertical = object.value(QStringLiteral("flipVertical")).toBool(false);
    if (object.contains(QStringLiteral("monocle"))) {
      const std::optional<WindowId> monocle = windowRef(object.value(QStringLiteral("monocle")));
      if (!monocle) return false;
      view.monocle = *monocle;
    }
    const QJsonObject weights = object.value(QStringLiteral("weights")).toObject();
    for (auto it = weights.begin(); it != weights.end(); ++it) {
      const std::optional<WindowId> hwnd = windowRef(QJsonValue(it.key()));
      if (!hwnd || !it.value().isDouble()) return fail(QStringLiteral("a broken weight"));
      view.weights[*hwnd] = it.value().toDouble();
    }
    return true;
  }

  bool readWorkspaces(const QJsonValue& value, TilingState& state) {
    if (!value.isArray()) return fail(QStringLiteral("no workspace list"));
    for (const QJsonValue& entry : value.toArray()) {
      const QJsonObject object = entry.toObject();
      SavedWorkspace workspace;
      workspace.monitor = object.value(QStringLiteral("monitor")).toString();
      workspace.desktop = object.value(QStringLiteral("desktop")).toString();
      if (workspace.monitor.isEmpty()) return fail(QStringLiteral("a workspace without monitor"));
      for (const QJsonValue& slotValue : object.value(QStringLiteral("slotList")).toArray()) {
        const QJsonObject slotObject = slotValue.toObject();
        SavedSlot slot;
        for (const QJsonValue& id : slotObject.value(QStringLiteral("windows")).toArray()) {
          const std::optional<WindowId> hwnd = windowRef(id);
          if (!hwnd) return false;
          slot.windows.push_back(*hwnd);
        }
        const QJsonValue top = slotObject.value(QStringLiteral("top"));
        if (slot.windows.empty() || !top.isDouble() || top.toInt() < 0 ||
            static_cast<size_t>(top.toInt()) >= slot.windows.size()) {
          return fail(QStringLiteral("a broken slot"));
        }
        slot.top = static_cast<size_t>(top.toInt());
        workspace.slotList.push_back(std::move(slot));
      }
      const QJsonValue layout = object.value(QStringLiteral("layout"));
      if (layout.isString()) workspace.layout = layout.toString();
      if (object.contains(QStringLiteral("view"))) {
        WorkspaceView view;
        if (!readView(object.value(QStringLiteral("view")).toObject(), view)) return false;
        workspace.view = std::move(view);
      }
      state.workspaces.push_back(std::move(workspace));
    }
    return true;
  }

  bool readFloating(const QJsonValue& value, TilingState& state) {
    if (!value.isArray()) return fail(QStringLiteral("no float list"));
    for (const QJsonValue& id : value.toArray()) {
      const std::optional<WindowId> hwnd = windowRef(id);
      if (!hwnd) return false;
      state.floating.push_back(*hwnd);
    }
    return true;
  }

  QString* error_;
  std::set<WindowId> listed_;
};

}  // namespace

TilingState captureTilingState(const TilingModel& model,
                               const std::map<WindowId, QRect>& floatRects, bool paused,
                               std::int64_t logonTime, const CaptureSources& sources) {
  TilingState state;
  state.logonTime = logonTime;
  state.paused = paused;

  // Each window is identified once; the ones that cannot be are left out everywhere.
  std::map<WindowId, bool> identified;
  auto keep = [&](WindowId hwnd) {
    const auto seen = identified.find(hwnd);
    if (seen != identified.end()) return seen->second;
    std::optional<WindowFacts> facts = sources.identify ? sources.identify(hwnd) : std::nullopt;
    const bool ok = facts.has_value();
    identified[hwnd] = ok;
    if (ok) {
      SavedWindow window;
      window.hwnd = hwnd;
      window.pid = facts->pid;
      window.exe = facts->processName;
      const auto rect = floatRects.find(hwnd);
      if (rect != floatRects.end()) window.floatRect = rect->second;
      state.windows.push_back(std::move(window));
    }
    return ok;
  };

  // Workspaces with windows, and empty ones that still have a layout or adjustments.
  std::set<WorkspaceKey> keys;
  for (const WorkspaceKey& key : model.keys()) keys.insert(key);
  for (const auto& entry : model.layouts()) keys.insert(entry.first);
  for (const auto& entry : model.views()) keys.insert(entry.first);

  for (const WorkspaceKey& key : keys) {
    const QString monitor = sources.monitorName ? sources.monitorName(key.monitor) : QString();
    if (monitor.isEmpty()) continue;
    SavedWorkspace workspace;
    workspace.monitor = monitor;
    workspace.desktop = key.desktop;
    workspace.slotList = keptSlots(model.slotList(key), keep);
    const auto layout = model.layouts().find(key);
    if (layout != model.layouts().end()) workspace.layout = layout->second;
    const auto view = model.views().find(key);
    if (view != model.views().end() && view->second != WorkspaceView{}) {
      WorkspaceView saved = view->second;
      if (saved.monocle != 0 && !keep(saved.monocle)) saved.monocle = 0;
      std::erase_if(saved.weights, [&](const auto& weight) { return !keep(weight.first); });
      workspace.view = std::move(saved);
    }
    if (workspace.slotList.empty() && !workspace.layout && !workspace.view) continue;
    state.workspaces.push_back(std::move(workspace));
  }

  for (const WindowId hwnd : model.floating()) {
    if (keep(hwnd)) state.floating.push_back(hwnd);
  }
  std::sort(state.windows.begin(), state.windows.end(),
            [](const SavedWindow& a, const SavedWindow& b) { return a.hwnd < b.hwnd; });
  return state;
}

QByteArray serializeTilingState(const TilingState& state) {
  QJsonObject root;
  root.insert(QStringLiteral("version"), state.version);
  root.insert(QStringLiteral("logonTime"), idText(static_cast<std::uint64_t>(state.logonTime)));
  root.insert(QStringLiteral("paused"), state.paused);

  QJsonArray windows;
  for (const SavedWindow& window : state.windows) {
    QJsonObject object;
    object.insert(QStringLiteral("hwnd"), idText(window.hwnd));
    object.insert(QStringLiteral("pid"), static_cast<qint64>(window.pid));
    object.insert(QStringLiteral("exe"), window.exe);
    if (window.floatRect) object.insert(QStringLiteral("floatRect"), rectJson(*window.floatRect));
    windows.append(object);
  }
  root.insert(QStringLiteral("windows"), windows);

  QJsonArray workspaces;
  for (const SavedWorkspace& workspace : state.workspaces) {
    QJsonObject object;
    object.insert(QStringLiteral("monitor"), workspace.monitor);
    object.insert(QStringLiteral("desktop"), workspace.desktop);
    QJsonArray slotArray;
    for (const SavedSlot& slot : workspace.slotList) {
      QJsonArray ids;
      for (const WindowId hwnd : slot.windows) ids.append(idText(hwnd));
      slotArray.append(QJsonObject{{QStringLiteral("windows"), ids},
                                   {QStringLiteral("top"), static_cast<qint64>(slot.top)}});
    }
    object.insert(QStringLiteral("slotList"), slotArray);
    if (workspace.layout) object.insert(QStringLiteral("layout"), *workspace.layout);
    if (workspace.view) object.insert(QStringLiteral("view"), viewJson(*workspace.view));
    workspaces.append(object);
  }
  root.insert(QStringLiteral("workspaces"), workspaces);

  QJsonArray floating;
  for (const WindowId hwnd : state.floating) floating.append(idText(hwnd));
  root.insert(QStringLiteral("floating"), floating);

  return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

std::optional<TilingState> parseTilingState(const QByteArray& json, QString* error) {
  if (error) error->clear();
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(json, &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    if (error) *error = QStringLiteral("not JSON: %1").arg(parseError.errorString());
    return std::nullopt;
  }
  return Reader(error).read(document.object());
}

// In order for a window to be considered for restoration upon a crash/reload from Waku three pieces
// of critea are required.
//  1. Both have a matching hwnd and not 0
//  2. Both share the same pId and not 0 (Meaning the application wasn't closed before the restore)
//  3. Both share the same executable name neither is empty
// If any of these fail, the window is disregarded as viable for restoration
bool isSameWindow(const SavedWindow& saved, const WindowFacts& now) {
  const bool hwndMatches = (saved.hwnd != 0 || now.hwnd != 0) && (saved.hwnd == now.hwnd);
  const bool pIdMatches = (saved.pid != 0 || now.pid != 0) && (saved.pid == now.pid);
  const bool processMatches = kernel::processNamesMatch(saved.exe, now.processName);

  return (hwndMatches && pIdMatches && processMatches);
}

}  // namespace waku::tiling
