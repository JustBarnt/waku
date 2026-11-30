// The decisions of the low-level keyboard hook (KeyHookMatcher): pure, no hook is installed.
#include <gtest/gtest.h>

#include "kernel/qt/key_hook_matcher.h"

using namespace waku::kernel;

namespace {

constexpr unsigned kAlt = 1;
constexpr unsigned kCtrl = 2;
constexpr unsigned kWin = 8;
constexpr unsigned kSpace = 0x20;
constexpr unsigned kY = 'Y';
constexpr unsigned kLWin = 0x5B;

HookKeyEvent press(unsigned vk, unsigned modifiers) { return {vk, true, false, modifiers}; }
HookKeyEvent release(unsigned vk, unsigned modifiers) { return {vk, false, false, modifiers}; }

KeyHookMatcher winSpace() {
  KeyHookMatcher matcher;
  matcher.add(HotkeyCombo{kWin, kSpace}, 7);
  return matcher;
}

}  // namespace

TEST(KeyHookMatcher, SwallowsAListedPressFiresOnceAndMasksWin) {
  KeyHookMatcher matcher = winSpace();
  const HookDecision decision = matcher.onKey(press(kSpace, kWin));
  EXPECT_TRUE(decision.swallow);
  EXPECT_EQ(decision.pressedId, 7);
  EXPECT_TRUE(decision.mask);
}

TEST(KeyHookMatcher, RepeatsAndTheReleaseAreSwallowedWithoutFiring) {
  KeyHookMatcher matcher = winSpace();
  matcher.onKey(press(kSpace, kWin));
  const HookDecision repeat = matcher.onKey(press(kSpace, kWin));
  EXPECT_TRUE(repeat.swallow);
  EXPECT_EQ(repeat.pressedId, 0);
  EXPECT_FALSE(repeat.mask);
  const HookDecision up = matcher.onKey(release(kSpace, kWin));
  EXPECT_TRUE(up.swallow);
  EXPECT_EQ(up.pressedId, 0);
  // Released: the next press fires again.
  EXPECT_EQ(matcher.onKey(press(kSpace, kWin)).pressedId, 7);
}

TEST(KeyHookMatcher, EverythingElsePasses) {
  KeyHookMatcher matcher = winSpace();
  // Space alone, and with other modifiers: typing goes on.
  EXPECT_FALSE(matcher.onKey(press(kSpace, 0)).swallow);
  EXPECT_FALSE(matcher.onKey(release(kSpace, 0)).swallow);
  EXPECT_FALSE(matcher.onKey(press(kSpace, kWin | kCtrl)).swallow);
  // Another key with Win.
  EXPECT_FALSE(matcher.onKey(press(kY, kWin)).swallow);
  // The modifier keys themselves, Win included, always pass.
  EXPECT_FALSE(matcher.onKey(press(kLWin, kWin)).swallow);
  EXPECT_FALSE(matcher.onKey(release(kLWin, 0)).swallow);
}

TEST(KeyHookMatcher, InjectedEventsPass) {
  KeyHookMatcher matcher = winSpace();
  HookKeyEvent injected = press(kSpace, kWin);
  injected.injected = true;
  const HookDecision decision = matcher.onKey(injected);
  EXPECT_FALSE(decision.swallow);
  EXPECT_EQ(decision.pressedId, 0);
  // The mask key the hook sends itself comes back injected and passes.
  HookKeyEvent mask{0xE8, true, true, kWin};
  EXPECT_FALSE(matcher.onKey(mask).swallow);
}

TEST(KeyHookMatcher, AMissedReleaseNeverSwallowsTheKeyForGood) {
  KeyHookMatcher matcher = winSpace();
  matcher.onKey(press(kSpace, kWin));
  // The release never arrived (the session locked). Space alone later must reach the program.
  EXPECT_FALSE(matcher.onKey(press(kSpace, 0)).swallow);
  EXPECT_FALSE(matcher.onKey(release(kSpace, 0)).swallow);
  EXPECT_EQ(matcher.onKey(press(kSpace, kWin)).pressedId, 7);

  matcher.onKey(release(kSpace, kWin));
  matcher.onKey(press(kSpace, kWin));
  matcher.resetHeld();  // the hook was installed again
  EXPECT_FALSE(matcher.onKey(release(kSpace, kWin)).swallow);
}

TEST(KeyHookMatcher, OnlyWinAndAltNeedTheMask) {
  KeyHookMatcher matcher;
  matcher.add(HotkeyCombo{kCtrl, kSpace}, 1);
  matcher.add(HotkeyCombo{kAlt, kSpace}, 2);
  EXPECT_FALSE(matcher.onKey(press(kSpace, kCtrl)).mask);
  matcher.onKey(release(kSpace, kCtrl));
  EXPECT_TRUE(matcher.onKey(press(kSpace, kAlt)).mask);
}

TEST(KeyHookMatcher, RemovedCombinationsPass) {
  KeyHookMatcher matcher = winSpace();
  EXPECT_FALSE(matcher.empty());
  matcher.remove(7);
  EXPECT_TRUE(matcher.empty());
  EXPECT_FALSE(matcher.onKey(press(kSpace, kWin)).swallow);
  matcher.remove(7);  // twice: nothing happens
}
