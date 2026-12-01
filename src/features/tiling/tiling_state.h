#pragma once

#include <QByteArray>
#include <QRect>
#include <QString>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <vector>

#include "features/tiling/tiling_model.h"
#include "features/tiling/window_placer.h"

namespace waku::tiling {

// The tiler's arrangement as it is saved to a file, so a crash, reload or quit of waku does not
// lose it (design.md, "State across a crash or reload"). Plain values and pure functions: the
// engine captures and restores, the service owns the file. UI-free; any thread.

// The file format. A file with another version is ignored and replaced, never migrated.
inline constexpr int kTilingStateVersion = 1;

// Who a saved window was: enough to tell, after waku starts again, whether the HWND that exists
// now is still that window (isSameWindow).
struct SavedWindow {
  WindowId hwnd = 0;
  quint32 pid = 0;
  QString exe;                     // WindowFacts::processName when saved
  std::optional<QRect> floatRect;  // the size it gets back when floated (TilingEngine)

  friend bool operator==(const SavedWindow&, const SavedWindow&) = default;
};

struct SavedSlot {
  std::vector<WindowId> windows;  // in stacking order; never empty
  size_t top = 0;                 // index of the visible window

  friend bool operator==(const SavedSlot&, const SavedSlot&) = default;
};

// One workspace. The monitor is its device name (\\.\DISPLAY1), not its HMONITOR, which can change
// when a display sleeps or reconnects.
struct SavedWorkspace {
  QString monitor;
  QString desktop;                    // the virtual desktop GUID
  std::vector<SavedSlot> slotList;    // in order; the first is the main one
  std::optional<QString> layout;      // the workspace's own layout, when it has one
  std::optional<WorkspaceView> view;  // its adjustments, when it has any

  friend bool operator==(const SavedWorkspace&, const SavedWorkspace&) = default;
};

struct TilingState {
  int version = kTilingStateVersion;
  // WTSINFOW::LogonTime of the session that wrote the file: a file from another logon session
  // (after a sign-out, a shutdown or a reboot) is not restored.
  std::int64_t logonTime = 0;
  bool paused = false;
  std::vector<SavedWindow> windows;  // every window named below, once
  std::vector<SavedWorkspace> workspaces;
  std::vector<WindowId> floating;

  friend bool operator==(const TilingState&, const TilingState&) = default;
};

// What capture needs from the platform. `identify` gives a window's pid and executable (nothing:
// it is gone, and it is left out); `monitorName` the device name of a monitor (empty: unknown,
// and its workspaces are left out).
struct CaptureSources {
  std::function<std::optional<WindowFacts>(WindowId)> identify;
  std::function<QString(MonitorId)> monitorName;
};

// The saved form of `model` and the engine's float sizes. A window that cannot be identified is
// left out, and its stack closes the gap.
TilingState captureTilingState(const TilingModel& model,
                               const std::map<WindowId, QRect>& floatRects, bool paused,
                               std::int64_t logonTime, const CaptureSources& sources);

QByteArray serializeTilingState(const TilingState& state);
// Nothing, and the reason in `error`, for broken JSON, another version or a file that names a
// window it does not list.
std::optional<TilingState> parseTilingState(const QByteArray& json, QString* error = nullptr);

// Whether `now`, the window that has the saved HWND today, is still the saved window. This decides
// what a restore brings back: no guessing, a window that fails the test is treated as new.
bool isSameWindow(const SavedWindow& saved, const WindowFacts& now);

}  // namespace waku::tiling
