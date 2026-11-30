#pragma once

#include <QString>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <vector>

namespace waku::kernel {

// A global hotkey as RegisterHotKey wants it: MOD_ALT 1, MOD_CONTROL 2, MOD_SHIFT 4, MOD_WIN 8.
struct HotkeyCombo {
  unsigned modifiers = 0;
  unsigned virtualKey = 0;
  bool operator==(const HotkeyCombo& other) const {
    return modifiers == other.modifiers && virtualKey == other.virtualKey;
  }
  bool operator<(const HotkeyCombo& other) const {
    return modifiers != other.modifiers ? modifiers < other.modifiers
                                        : virtualKey < other.virtualKey;
  }
};
// "alt+e", "ctrl+shift+f5", "alt + shift + oem_4": the combination, or nullopt when the text is not
// one. The syntax, the key names and the error text are in kernel/qt/key_names.h
// (parseHotkeyCombo).
std::optional<HotkeyCombo> parseHotkey(const QString& keys);

// What registering a combination did.
enum class RegisterResult {
  Registered,
  Taken,   // another program or Windows owns it (ERROR_HOTKEY_ALREADY_REGISTERED)
  Failed,  // any other failure (a hook that cannot be installed, a bad key)
};

// Where the keys live. Two real ones: RegisterHotKey on the GUI thread, which receives WM_HOTKEY
// through a native event filter in Qt's own message loop (kernel/win32/hotkeys_win.cpp), and the
// low-level keyboard hook for combinations Windows owns (kernel/win32/keyboard_hook.cpp). Tests
// replace both with fakes (kernel/testing/hotkeys_fixtures.h). Many ids, one per distinct
// combination.
class HotkeyBackend {
 public:
  virtual ~HotkeyBackend() = default;
  virtual RegisterResult registerKey(const HotkeyCombo& combo, int id) = 0;
  virtual void unregisterKey(int id) = 0;
  // Called on the GUI thread with the id of a key that was pressed.
  void setPressedHandler(std::function<void(int)> handler) { pressed_ = std::move(handler); }

 protected:
  void emitPressed(int id) {
    if (pressed_) pressed_(id);
  }

 private:
  std::function<void(int)> pressed_;
};

// The real backends (kernel/win32/hotkeys_win.cpp, kernel/win32/keyboard_hook.cpp).
std::unique_ptr<HotkeyBackend> makeWin32HotkeyBackend();
std::unique_ptr<HotkeyBackend> makeWin32KeyHookBackend();

// The hotkeys of a run: every user (host GlobalShortcut, the wallpaper gallery, wakukeys) adds a
// combination with a callback and removes it by the handle. Two users on one combination share
// one registration and all fire. The backend is built on the first add: the real one when
// liveDesktop("hotkeys") is true, otherwise none, and then every add fails quietly (`active()` is
// false).
//
// Taking over: an add with `takeOver` (a `!` before the keys) whose combination Windows already
// owns (RegisterResult::Taken: win+space, win+e) goes to the low-level keyboard hook instead. The
// hook backend is built on the first such add and stops when its last key is removed, so a run
// without a `!` binding never installs a hook. Anything else that fails stays unbound.
//
// Threading: GUI thread only (the hook's own thread is behind its backend). Process-wide state, so
// one instance (see docs/architecture.md).
class Hotkeys {
 public:
  using Handle = int;
  static Hotkeys& instance();
  ~Hotkeys();

  // True when a backend exists (or would be built): false on a desktop that is not live.
  bool active();
  // A handle > 0, or 0 when the combination could not be registered. A refused combination is
  // logged once.
  Handle add(const HotkeyCombo& combo, std::function<void()> pressed, bool takeOver = false);
  // Unknown handles are ignored. The combination is released with its last handle.
  void remove(Handle handle);
  // Whether `handle` is held by the keyboard hook (taken over from Windows). Tests and status.
  bool isTakenOver(Handle handle) const;

  // Tests: replace the backend (nullptr: inert) and drop every registration. Also turns the hook
  // off until setHookBackendForTests: a test never installs the real keyboard hook.
  void setBackendForTests(std::unique_ptr<HotkeyBackend> backend);
  // Tests: the hook backend the next takeover uses (nullptr: takeovers fail).
  void setHookBackendForTests(std::unique_ptr<HotkeyBackend> hook);
  // Tests: forget the backends so the next add builds the default ones again.
  void resetForTests();

 private:
  Hotkeys() = default;
  struct Slot {
    int backendId = 0;
    bool hooked = false;  // held by hook_, not backend_
    std::vector<Handle> handles;
  };
  void resolveBackend();
  HotkeyBackend* hookBackend();
  void dispatch(int backendId);
  void clear();

  std::unique_ptr<HotkeyBackend> backend_;
  std::unique_ptr<HotkeyBackend> hook_;
  bool hookForTests_ = false;  // hook_ was set by a test: never build the real one
  bool resolved_ = false;
  int nextBackendId_ = 0x2000;
  Handle nextHandle_ = 1;
  std::map<HotkeyCombo, Slot> slots_;
  std::map<Handle, std::pair<HotkeyCombo, std::function<void()>>> handles_;
  std::set<HotkeyCombo> reported_;
};

}  // namespace waku::kernel
