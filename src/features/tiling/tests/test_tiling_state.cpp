#include <gtest/gtest.h>

#include <algorithm>
#include <map>
#include <set>

#include "features/tiling/tiling_model.h"
#include "features/tiling/tiling_state.h"

using waku::tiling::CaptureSources;
using waku::tiling::isSameWindow;
using waku::tiling::kTilingStateVersion;
using waku::tiling::parseTilingState;
using waku::tiling::SavedSlot;
using waku::tiling::SavedWindow;
using waku::tiling::serializeTilingState;
using waku::tiling::TilingModel;
using waku::tiling::TilingState;
using waku::tiling::WindowFacts;
using waku::tiling::WindowId;
using waku::tiling::WorkspaceKey;
using waku::tiling::WorkspaceView;

namespace {

const WorkspaceKey kA{1, QStringLiteral("{D1}")};
const WorkspaceKey kB{1, QStringLiteral("{D2}")};
const WorkspaceKey kOther{9, QStringLiteral("{D1}")};  // a monitor capture cannot name

constexpr std::int64_t kLogon = 134'000'000'000'000'000;  // a FILETIME, above 2^53

// Every window exists as pid hwnd+1000 in "app<hwnd>.exe", except the ones in `gone`.
CaptureSources sources(std::set<WindowId> gone = {}) {
  CaptureSources out;
  out.identify = [gone](WindowId hwnd) -> std::optional<WindowFacts> {
    if (gone.count(hwnd)) return std::nullopt;
    WindowFacts facts;
    facts.hwnd = hwnd;
    facts.pid = static_cast<quint32>(hwnd + 1000);
    facts.processName = QStringLiteral("app%1.exe").arg(hwnd);
    return facts;
  };
  out.monitorName = [](waku::tiling::MonitorId monitor) {
    return monitor == 1 ? QStringLiteral("\\\\.\\DISPLAY1") : QString();
  };
  return out;
}

TilingState capture(const TilingModel& model, std::set<WindowId> gone = {},
                    const std::map<WindowId, QRect>& floatRects = {}, bool paused = false) {
  return waku::tiling::captureTilingState(model, floatRects, paused, kLogon, sources(gone));
}

}  // namespace

// --- the model's revision

TEST(TilingModelRevision, EveryChangeMovesIt) {
  TilingModel model;
  std::uint64_t last = model.revision();
  auto moved = [&] {
    const bool changed = model.revision() != last;
    last = model.revision();
    return changed;
  };
  model.add(kA, 1);
  EXPECT_TRUE(moved()) << "add";
  model.add(kA, 2);
  model.add(kA, 3);
  moved();
  EXPECT_TRUE(model.swap(1, 2));
  EXPECT_TRUE(moved()) << "swap";
  EXPECT_TRUE(model.promote(1));
  EXPECT_TRUE(moved()) << "promote";
  EXPECT_TRUE(model.stackOnto(3, 1));
  EXPECT_TRUE(moved()) << "stackOnto";
  EXPECT_NE(model.cycle(1, 1), 0u);
  EXPECT_TRUE(moved()) << "cycle";
  EXPECT_TRUE(model.unstack(3));
  EXPECT_TRUE(moved()) << "unstack";
  model.setLayout(kA, QStringLiteral("rows"));
  EXPECT_TRUE(moved()) << "setLayout";
  model.edit(kA).flipHorizontal = true;
  EXPECT_TRUE(moved()) << "edit";
  model.setFloating(2, true);
  EXPECT_TRUE(moved()) << "setFloating";
  model.forget(2);
  EXPECT_TRUE(moved()) << "forget";
  model.clear();
  EXPECT_TRUE(moved()) << "clear";
}

TEST(TilingModelRevision, ReadsLeaveItAlone) {
  TilingModel model;
  model.add(kA, 1);
  const std::uint64_t before = model.revision();
  (void)model.stack(kA);
  (void)model.view(kA);
  (void)model.layout(kA, QStringLiteral("tall"));
  (void)model.isFloating(1);
  EXPECT_EQ(model.revision(), before);
}

// --- capture

TEST(TilingState, CaptureKeepsOrderStacksAndTop) {
  TilingModel model;
  model.add(kA, 10);
  model.add(kA, 11);
  model.add(kA, 12);
  ASSERT_TRUE(model.stackOnto(12, 10));  // slot 0: 10, 12 (top 12)
  const TilingState state = capture(model);
  ASSERT_EQ(state.workspaces.size(), 1u);
  EXPECT_EQ(state.workspaces[0].monitor, QStringLiteral("\\\\.\\DISPLAY1"));
  EXPECT_EQ(state.workspaces[0].desktop, QStringLiteral("{D1}"));
  ASSERT_EQ(state.workspaces[0].slotList.size(), 2u);
  EXPECT_EQ(state.workspaces[0].slotList[0], (SavedSlot{{10, 12}, 1}));
  EXPECT_EQ(state.workspaces[0].slotList[1], (SavedSlot{{11}, 0}));
  ASSERT_EQ(state.windows.size(), 3u);
  EXPECT_EQ(state.windows[0].pid, 1010u);
  EXPECT_EQ(state.windows[0].exe, QStringLiteral("app10.exe"));
  EXPECT_EQ(state.logonTime, kLogon);
}

TEST(TilingState, CaptureKeepsLayoutsViewsFloatsAndPause) {
  TilingModel model;
  model.add(kA, 1);
  model.add(kA, 2);
  model.setLayout(kA, QStringLiteral("rows"));
  model.edit(kA).ratio = 0.6;
  model.edit(kA).monocle = 2;
  model.edit(kA).weights[1] = 1.5;
  model.setLayout(kB, QStringLiteral("monocle"));  // an empty desktop keeps its layout
  model.setFloating(5, true);
  const TilingState state = capture(model, {}, {{5, QRect(10, 20, 300, 200)}}, true);

  EXPECT_TRUE(state.paused);
  ASSERT_EQ(state.workspaces.size(), 2u);
  EXPECT_EQ(state.workspaces[0].layout, QStringLiteral("rows"));
  ASSERT_TRUE(state.workspaces[0].view.has_value());
  EXPECT_EQ(state.workspaces[0].view->ratio, 0.6);
  EXPECT_EQ(state.workspaces[0].view->monocle, 2u);
  EXPECT_EQ(state.workspaces[0].view->weights.at(1), 1.5);
  EXPECT_TRUE(state.workspaces[1].slotList.empty());
  EXPECT_EQ(state.workspaces[1].layout, QStringLiteral("monocle"));
  EXPECT_EQ(state.floating, std::vector<WindowId>{5});
  const auto floated = std::find_if(state.windows.begin(), state.windows.end(),
                                    [](const SavedWindow& w) { return w.hwnd == 5; });
  ASSERT_NE(floated, state.windows.end());
  EXPECT_EQ(floated->floatRect, QRect(10, 20, 300, 200));
}

TEST(TilingState, CaptureLeavesOutAWindowThatIsGone) {
  TilingModel model;
  model.add(kA, 10);
  model.add(kA, 11);
  model.add(kA, 12);
  model.add(kA, 13);
  ASSERT_TRUE(model.stackOnto(12, 11));  // slot 1: 11, 12 (top 12)
  ASSERT_TRUE(model.stackOnto(13, 11));  // slot 1: 11, 12, 13 (top 13)
  ASSERT_TRUE(model.raiseInStack(12));   // top 12
  model.edit(kA).monocle = 12;
  model.edit(kA).weights[12] = 2.0;
  model.setFloating(20, true);

  const TilingState state = capture(model, {12, 20});
  ASSERT_EQ(state.workspaces.size(), 1u);
  // The top left: the next window down shows, as TilingModel::remove does.
  EXPECT_EQ(state.workspaces[0].slotList[1], (SavedSlot{{11, 13}, 1}));
  ASSERT_TRUE(state.workspaces[0].view.has_value());
  EXPECT_EQ(state.workspaces[0].view->monocle, 0u);
  EXPECT_TRUE(state.workspaces[0].view->weights.empty());
  EXPECT_TRUE(state.floating.empty());
  for (const SavedWindow& window : state.windows) EXPECT_NE(window.hwnd, 12u);
}

TEST(TilingState, CaptureSkipsAMonitorItCannotName) {
  TilingModel model;
  model.add(kOther, 1);
  model.add(kA, 2);
  const TilingState state = capture(model);
  ASSERT_EQ(state.workspaces.size(), 1u);
  EXPECT_EQ(state.workspaces[0].desktop, QStringLiteral("{D1}"));
  ASSERT_EQ(state.windows.size(), 1u);
  EXPECT_EQ(state.windows[0].hwnd, 2u);
}

// --- JSON

TEST(TilingState, RoundTripsThroughJson) {
  TilingModel model;
  const WindowId big = (WindowId{1} << 60) + 7;  // loses its low bits as a JSON number
  model.add(kA, big);
  model.add(kA, 11);
  ASSERT_TRUE(model.stackOnto(11, big));
  model.add(kA, 12);
  model.setLayout(kA, QStringLiteral("columns"));
  model.edit(kA).flipVertical = true;
  model.edit(kA).weights[12] = 0.5;
  model.setLayout(kB, QStringLiteral("rows"));
  model.setFloating(30, true);
  const TilingState state = capture(model, {}, {{30, QRect(-5, 0, 640, 480)}}, true);

  QString error;
  const std::optional<TilingState> back = parseTilingState(serializeTilingState(state), &error);
  ASSERT_TRUE(back.has_value()) << qPrintable(error);
  EXPECT_EQ(*back, state);
}

TEST(TilingState, RejectsWhatItCannotTrust) {
  auto rejects = [](const QByteArray& json) {
    QString error;
    const bool rejected = !parseTilingState(json, &error).has_value();
    return rejected && !error.isEmpty();
  };
  EXPECT_TRUE(rejects("not json"));
  EXPECT_TRUE(rejects("[]"));
  EXPECT_TRUE(
      rejects(R"({"version":2,"logonTime":"1","windows":[],"workspaces":[],"floating":[]})"));
  EXPECT_TRUE(rejects(R"({"version":1,"windows":[],"workspaces":[],"floating":[]})"));
  // A slot that names a window the list does not have.
  EXPECT_TRUE(rejects(R"({"version":1,"logonTime":"1","windows":[],"workspaces":[
    {"monitor":"M","desktop":"D","slotList":[{"windows":["5"],"top":0}]}],"floating":[]})"));
  // A top past the end of its stack.
  EXPECT_TRUE(rejects(R"({"version":1,"logonTime":"1","windows":[{"hwnd":"5","pid":1,"exe":"a"}],
    "workspaces":[{"monitor":"M","desktop":"D","slotList":[{"windows":["5"],"top":1}]}],
    "floating":[]})"));
  // The same window listed twice.
  EXPECT_TRUE(rejects(R"({"version":1,"logonTime":"1","windows":[{"hwnd":"5","pid":1,"exe":"a"},
    {"hwnd":"5","pid":1,"exe":"a"}],"workspaces":[],"floating":[]})"));
}

TEST(TilingState, AcceptsAnEmptyArrangement) {
  TilingState empty;
  empty.logonTime = kLogon;
  const std::optional<TilingState> back = parseTilingState(serializeTilingState(empty));
  ASSERT_TRUE(back.has_value());
  EXPECT_EQ(back->version, kTilingStateVersion);
  EXPECT_EQ(*back, empty);
}

// --- the same window

namespace {
SavedWindow saved() {
  SavedWindow window;
  window.hwnd = 42;
  window.pid = 1234;
  window.exe = QStringLiteral("Code.exe");
  return window;
}
WindowFacts facts() {
  WindowFacts now;
  now.hwnd = 42;
  now.pid = 1234;
  now.processName = QStringLiteral("Code.exe");
  return now;
}
}  // namespace

TEST(TilingStateSameWindow, MatchingWindowIsTheSame) {
  EXPECT_TRUE(isSameWindow(saved(), facts()));
}

TEST(TilingStateSameWindow, AnotherProcessIsNot) {
  WindowFacts now = facts();
  now.pid = 999;
  EXPECT_FALSE(isSameWindow(saved(), now));
}

TEST(TilingStateSameWindow, AnotherExecutableIsNot) {
  WindowFacts now = facts();
  now.processName = QStringLiteral("notepad.exe");
  EXPECT_FALSE(isSameWindow(saved(), now));
}

TEST(TilingStateSameWindow, ProcessNameMatchesInsensitive) {
  WindowFacts now = facts();
  now.processName = QStringLiteral("code.exe");
  EXPECT_TRUE(isSameWindow(saved(), now));
}

TEST(TilingStateSameWindow, MissingHandleIsNot) {
  SavedWindow before = saved();
  WindowFacts now = facts();
  before.hwnd = 0;
  now.hwnd = 0;
  EXPECT_FALSE(isSameWindow(before, now));
}

TEST(TilingStateSameWindow, UnknownPidIsNot) {
  SavedWindow before = saved();
  WindowFacts now = facts();
  before.pid = 0;
  now.pid = 0;
  EXPECT_FALSE(isSameWindow(before, now));
}

TEST(TilingStateSameWindow, UnknownExeIsNot) {
  SavedWindow before = saved();
  WindowFacts now = facts();
  before.exe = QString("");
  now.processName = QString("");
  EXPECT_FALSE(isSameWindow(before, now));
}
