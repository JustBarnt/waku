// kernel::Hotkeys and parseHotkey on the fake backend: no test registers a real hotkey on the
// machine.
#include <gtest/gtest.h>

#include "kernel/qt/hotkeys.h"
#include "kernel/qt/key_names.h"
#include "kernel/testing/hotkeys_fixtures.h"

using namespace waku::kernel;

namespace {

HotkeyCombo combo(const char* keys) { return parseHotkey(QString::fromLatin1(keys)).value(); }

}  // namespace

TEST(HotkeysParse, ReadsModifiersAndKeys) {
  const auto altSpace = parseHotkey(QStringLiteral("Alt + Space"));
  ASSERT_TRUE(altSpace.has_value());
  EXPECT_EQ(altSpace->modifiers, 1u);
  EXPECT_EQ(altSpace->virtualKey, 0x20u);
  const auto altE = parseHotkey(QStringLiteral(" Alt + E "));
  ASSERT_TRUE(altE.has_value());
  EXPECT_EQ(altE->modifiers, 1u);
  EXPECT_EQ(altE->virtualKey, static_cast<unsigned>('E'));
  const auto f5 = parseHotkey(QStringLiteral("ctrl+shift+f5"));
  ASSERT_TRUE(f5.has_value());
  EXPECT_EQ(f5->modifiers, 6u);
  EXPECT_EQ(f5->virtualKey, 0x74u);
  EXPECT_EQ(parseHotkey(QStringLiteral("win+space"))->modifiers, 8u);
  EXPECT_FALSE(parseHotkey(QStringLiteral("alt")).has_value());
  EXPECT_FALSE(parseHotkey(QStringLiteral("a+b")).has_value());
  EXPECT_FALSE(parseHotkey(QStringLiteral("f25")).has_value());
  EXPECT_FALSE(parseHotkey(QStringLiteral("f99")).has_value());
  EXPECT_FALSE(parseHotkey(QString()).has_value());
}

// The whkd spelling of wakukeys' keys file and the short one of GlobalShortcut are one syntax.
TEST(HotkeysParse, ReadsBothSpellings) {
  const auto whkd = parseHotkey(QStringLiteral("alt + shift + oem_4"));
  ASSERT_TRUE(whkd.has_value());
  EXPECT_EQ(whkd->modifiers, 5u);
  EXPECT_EQ(whkd->virtualKey, 0xDBu);
  const auto shortForm = parseHotkey(QStringLiteral("alt+shift+oem_4"));
  ASSERT_TRUE(shortForm.has_value());
  EXPECT_EQ(*shortForm, *whkd);
  EXPECT_EQ(parseHotkey(QStringLiteral("ctrl+oem_period"))->virtualKey, 0xBEu);
  EXPECT_EQ(parseHotkey(QStringLiteral("alt+left"))->virtualKey, 0x25u);
}

TEST(HotkeysParse, ModifierAliasesOfBothSpellings) {
  for (const char* win : {"win", "lwin", "rwin", "windows", "super", "meta", "WIN"}) {
    EXPECT_EQ(modifierForName(QString::fromLatin1(win)), 8u) << win;
  }
  for (const char* alt : {"alt", "lalt", "ralt", "menu", "lmenu", "rmenu"}) {
    EXPECT_EQ(modifierForName(QString::fromLatin1(alt)), 1u) << alt;
  }
  for (const char* ctrl : {"ctrl", "control", "lctrl", "rctrl", "lcontrol", "rcontrol"}) {
    EXPECT_EQ(modifierForName(QString::fromLatin1(ctrl)), 2u) << ctrl;
  }
  for (const char* shift : {"shift", "lshift", "rshift"}) {
    EXPECT_EQ(modifierForName(QString::fromLatin1(shift)), 4u) << shift;
  }
  EXPECT_FALSE(modifierForName(QStringLiteral("a")).has_value());
  EXPECT_EQ(parseHotkey(QStringLiteral("super+space"))->modifiers, 8u);
  EXPECT_EQ(parseHotkey(QStringLiteral("rctrl + lalt + e"))->modifiers, 3u);
}

TEST(HotkeysParse, SaysWhyATextIsNoCombination) {
  EXPECT_EQ(parseHotkeyCombo(QStringLiteral("alt+banana")).error,
            QStringLiteral("unknown key 'banana'"));
  EXPECT_EQ(parseHotkeyCombo(QStringLiteral("a+b")).error,
            QStringLiteral("two keys in 'a+b' (only modifiers may be combined)"));
  EXPECT_EQ(parseHotkeyCombo(QStringLiteral("alt + shift")).error,
            QStringLiteral("no key in 'alt + shift'"));
  EXPECT_EQ(parseHotkeyCombo(QStringLiteral("alt++e")).error,
            QStringLiteral("empty key name in 'alt++e'"));
  EXPECT_FALSE(parseHotkeyCombo(QStringLiteral("alt+")).combo.has_value());
  EXPECT_TRUE(parseHotkeyCombo(QStringLiteral("alt+e")).error.isEmpty());
}

TEST(HotkeysNames, NamesOfTheKeyTable) {
  const struct {
    const char* name;
    unsigned vk;
  } cases[] = {
      {"a", 'A'},          {"Z", 'Z'},          {"0", '0'},           {"9", '9'},
      {"f1", 0x70},        {"F24", 0x87},       {"left", 0x25},       {"up", 0x26},
      {"right", 0x27},     {"down", 0x28},      {"tab", 0x09},        {"space", 0x20},
      {"return", 0x0D},    {"enter", 0x0D},     {"escape", 0x1B},     {"home", 0x24},
      {"end", 0x23},       {"pageup", 0x21},    {"prior", 0x21},      {"pagedown", 0x22},
      {"next", 0x22},      {"insert", 0x2D},    {"delete", 0x2E},     {"numpad0", 0x60},
      {"numpad9", 0x69},   {"multiply", 0x6A},  {"oem_1", 0xBA},      {"oem_plus", 0xBB},
      {"oem_comma", 0xBC}, {"oem_minus", 0xBD}, {"oem_period", 0xBE}, {"oem_2", 0xBF},
      {"oem_3", 0xC0},     {"oem_4", 0xDB},     {"oem_5", 0xDC},      {"oem_6", 0xDD},
      {"oem_7", 0xDE},     {"oem_8", 0xDF},     {"volume_up", 0xAF},  {"media_play_pause", 0xB3}};
  for (const auto& entry : cases) {
    const std::optional<unsigned> key = virtualKeyForName(QString::fromLatin1(entry.name));
    ASSERT_TRUE(key.has_value()) << entry.name;
    EXPECT_EQ(*key, entry.vk) << entry.name;
  }
}

TEST(HotkeysNames, UnknownNamesAndModifiersAreNotKeys) {
  EXPECT_FALSE(virtualKeyForName(QStringLiteral("banana")).has_value());
  EXPECT_FALSE(virtualKeyForName(QStringLiteral("f25")).has_value());
  EXPECT_FALSE(virtualKeyForName(QStringLiteral("alt")).has_value());
  EXPECT_FALSE(virtualKeyForName(QString()).has_value());
  EXPECT_FALSE(virtualKeyForName(QStringLiteral("!")).has_value());
}

TEST(HotkeysRegistry, SharesOneRegistrationAndReleasesWithTheLastHandle) {
  ScopedFakeHotkeys fake;
  Hotkeys& hotkeys = Hotkeys::instance();
  int a = 0;
  int b = 0;
  const auto h1 = hotkeys.add(combo("alt+e"), [&] { ++a; });
  const auto h2 = hotkeys.add(combo("alt+e"), [&] { ++b; });
  ASSERT_GT(h1, 0);
  ASSERT_GT(h2, 0);
  EXPECT_EQ(fake.backend->registered.size(), 1u);
  EXPECT_TRUE(fake.backend->press(combo("alt+e")));
  EXPECT_EQ(a, 1);
  EXPECT_EQ(b, 1);
  hotkeys.remove(h1);
  EXPECT_EQ(fake.backend->registered.size(), 1u);
  hotkeys.remove(h2);
  EXPECT_TRUE(fake.backend->registered.empty());
  hotkeys.remove(h2);  // unknown handle: ignored
}

TEST(HotkeysRegistry, ATakenCombinationFailsAndAnInertDesktopHasNoBackend) {
  {
    ScopedFakeHotkeys fake;
    fake.backend->taken.insert(combo("alt+e"));
    EXPECT_EQ(Hotkeys::instance().add(combo("alt+e"), [] {}), 0);
    EXPECT_GT(Hotkeys::instance().add(combo("alt+f"), [] {}), 0);
  }
  // The offscreen platform is not a live desktop: the default backend is never built, and neither
  // is the keyboard hook, even for a takeover.
  Hotkeys::instance().resetForTests();
  EXPECT_FALSE(Hotkeys::instance().active());
  EXPECT_EQ(Hotkeys::instance().add(combo("alt+e"), [] {}), 0);
  EXPECT_EQ(Hotkeys::instance().add(combo("win+space"), [] {}, true), 0);
  Hotkeys::instance().resetForTests();
}

TEST(HotkeysParse, ALeadingBangAsksForATakeover) {
  const HotkeyParse bang = parseHotkeyCombo(QStringLiteral(" !win + space"));
  ASSERT_TRUE(bang.combo.has_value());
  EXPECT_TRUE(bang.takeOver);
  EXPECT_EQ(bang.combo->modifiers, 8u);
  EXPECT_EQ(bang.combo->virtualKey, 0x20u);
  // The combination is the same with or without `!`: one key, two ways to claim it.
  EXPECT_EQ(*bang.combo, *parseHotkey(QStringLiteral("win+space")));
  EXPECT_FALSE(parseHotkeyCombo(QStringLiteral("win+space")).takeOver);
  EXPECT_FALSE(parseHotkeyCombo(QStringLiteral("!")).combo.has_value());
  EXPECT_FALSE(parseHotkeyCombo(QStringLiteral("win+!space")).combo.has_value());
}

TEST(HotkeysTakeOver, ACombinationWindowsOwnsGoesToTheHook) {
  ScopedFakeHotkeys fake;
  fake.backend->taken.insert(combo("win+space"));
  int fired = 0;
  const auto handle = Hotkeys::instance().add(combo("win+space"), [&] { ++fired; }, true);
  ASSERT_GT(handle, 0);
  EXPECT_TRUE(Hotkeys::instance().isTakenOver(handle));
  EXPECT_TRUE(fake.backend->registered.empty());
  EXPECT_EQ(fake.hook->registered.size(), 1u);
  EXPECT_TRUE(fake.hook->press(combo("win+space")));
  EXPECT_EQ(fired, 1);
  // The last handle gives the key back: the hook drops it.
  Hotkeys::instance().remove(handle);
  EXPECT_TRUE(fake.hook->registered.empty());
}

TEST(HotkeysTakeOver, WithoutTheBangATakenCombinationStaysUnbound) {
  ScopedFakeHotkeys fake;
  fake.backend->taken.insert(combo("win+space"));
  EXPECT_EQ(Hotkeys::instance().add(combo("win+space"), [] {}), 0);
  EXPECT_TRUE(fake.hook->registered.empty());
}

TEST(HotkeysTakeOver, AFreeCombinationIsRegisteredNormallyEvenWithTheBang) {
  ScopedFakeHotkeys fake;
  const auto handle = Hotkeys::instance().add(combo("win+y"), [] {}, true);
  ASSERT_GT(handle, 0);
  EXPECT_FALSE(Hotkeys::instance().isTakenOver(handle));
  EXPECT_EQ(fake.backend->registered.size(), 1u);
  EXPECT_TRUE(fake.hook->registered.empty());
}

TEST(HotkeysTakeOver, OnlyATakenCombinationIsTakenOver) {
  ScopedFakeHotkeys fake;
  // Any other failure (a bad key, a broken call) is not Windows owning the key: no hook.
  fake.backend->failing = true;
  EXPECT_EQ(Hotkeys::instance().add(combo("win+space"), [] {}, true), 0);
  EXPECT_TRUE(fake.hook->registered.empty());
}

TEST(HotkeysTakeOver, AHookThatCannotInstallLeavesTheKeyUnbound) {
  ScopedFakeHotkeys fake;
  fake.backend->taken.insert(combo("win+space"));
  fake.hook->failing = true;
  EXPECT_EQ(Hotkeys::instance().add(combo("win+space"), [] {}, true), 0);
}

TEST(HotkeysTakeOver, ATestBackendNeverBringsTheRealHook) {
  // Only a backend, no fake hook: a takeover fails instead of hooking the user's keyboard.
  auto* backend = new FakeHotkeyBackend;
  backend->taken.insert(combo("win+space"));
  Hotkeys::instance().setBackendForTests(std::unique_ptr<HotkeyBackend>(backend));
  EXPECT_EQ(Hotkeys::instance().add(combo("win+space"), [] {}, true), 0);
  Hotkeys::instance().resetForTests();
}
