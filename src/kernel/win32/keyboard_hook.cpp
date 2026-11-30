#include <windows.h>
#include <wtsapi32.h>

#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>
#include <QString>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <future>
#include <memory>
#include <mutex>
#include <thread>

#include "kernel/qt/hotkeys.h"
#include "kernel/qt/key_hook_matcher.h"

namespace waku::kernel {
namespace {

constexpr UINT kReinstall = WM_APP + 1;  // wParam: why (the Reason values)
constexpr WORD kMaskKey = 0xE8;          // an unassigned virtual key (AutoHotkey's #MenuMaskKey)

enum Reason : WPARAM { kSlowCall = 1, kUnlock = 2, kResume = 3 };

// LowLevelHooksTimeout (HKCU\Control Panel\Desktop, milliseconds): how long Windows waits for a
// low-level hook before it skips it, and after enough timeouts removes it without telling. 300 ms
// when the value is absent; Windows caps it at 1000 ms.
std::chrono::milliseconds hookTimeout() {
  DWORD value = 0;
  DWORD size = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"LowLevelHooksTimeout",
                   RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS ||
      value == 0) {
    value = 300;
  }
  return std::chrono::milliseconds(std::min<DWORD>(value, 1000));
}

unsigned heldModifiers() {
  const auto down = [](int vk) { return (GetAsyncKeyState(vk) & 0x8000) != 0; };
  unsigned modifiers = 0;
  if (down(VK_MENU)) modifiers |= 1;
  if (down(VK_CONTROL)) modifiers |= 2;
  if (down(VK_SHIFT)) modifiers |= 4;
  if (down(VK_LWIN) || down(VK_RWIN)) modifiers |= 8;
  return modifiers;
}

// The low-level keyboard hook (WH_KEYBOARD_LL, documented) for combinations Windows owns, as a
// HotkeyBackend of the Hotkeys singleton, which owns it.
//
// Threads. The hook runs on a thread of its own with its own message loop: Windows calls a
// low-level hook on the thread that installed it, through that thread's messages, and waits for
// it before every keystroke reaches any program, so a slow GUI frame must never be in that path.
// - GUI thread: registerKey, unregisterKey, the destructor; it owns the binding table (matcher_),
//   which it changes under mutex_.
// - Hook thread: installs the hook, runs hookProc for every key event (reads matcher_ under mutex_,
//   posts a match to the GUI thread, sends the mask key), and watches session unlock and resume
//   with a hidden window. It sleeps in GetMessage between keys.
// - Stop: the GUI thread posts WM_QUIT to the hook thread (stop(), when the last key is removed and
//   in the destructor) and joins it; the hook thread leaves its loop, unhooks
//   (UnhookWindowsHookEx) and destroys its window. A press already posted to the GUI thread is
//   dropped once the backend is gone (alive_).
//
// Guards. The callback only reads the table, posts and returns. Windows removes a hook that
// overruns LowLevelHooksTimeout without notice, so a call that took more than half of it, a
// session unlock and a resume from sleep install the hook again. Keys are never logged.
class Win32KeyHook final : public HotkeyBackend {
 public:
  ~Win32KeyHook() override {
    *alive_ = false;
    stop();
  }

  RegisterResult registerKey(const HotkeyCombo& combo, int id) override {
    {
      std::lock_guard lock(mutex_);
      matcher_.add(combo, id);
    }
    if (!start()) {
      std::lock_guard lock(mutex_);
      matcher_.remove(id);
      return RegisterResult::Failed;
    }
    return RegisterResult::Registered;
  }

  void unregisterKey(int id) override {
    bool empty = false;
    {
      std::lock_guard lock(mutex_);
      matcher_.remove(id);
      empty = matcher_.empty();
    }
    if (empty) stop();
  }

 private:
  // Starts the hook thread unless it runs; true once the hook is installed.
  bool start() {
    if (thread_.joinable()) return true;
    std::promise<bool> installed;
    std::future<bool> result = installed.get_future();
    thread_ =
        std::thread([this, promise = std::move(installed)]() mutable { run(std::move(promise)); });
    if (!result.get()) {
      thread_.join();
      postLog(QStringLiteral("Hotkeys: the keyboard hook could not be installed"));
      return false;
    }
    return true;
  }

  void stop() {
    if (!thread_.joinable()) return;
    PostThreadMessageW(threadId_.load(), WM_QUIT, 0, 0);
    thread_.join();
    threadId_ = 0;
  }

  void run(std::promise<bool> installed) {
    threadId_ = GetCurrentThreadId();
    MSG msg;
    // The message queue exists before anyone posts to it.
    PeekMessageW(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    slowCall_ = hookTimeout() / 2;
    current_.store(this);
    hook_ =
        SetWindowsHookExW(WH_KEYBOARD_LL, &Win32KeyHook::hookProc, GetModuleHandleW(nullptr), 0);
    if (!hook_) {
      current_.store(nullptr);
      installed.set_value(false);
      return;
    }
    createWindow();
    installed.set_value(true);
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
      if (msg.hwnd == nullptr && msg.message == kReinstall) {
        reinstall(msg.wParam);
        continue;
      }
      TranslateMessage(&msg);
      DispatchMessageW(&msg);
    }
    destroyWindow();
    if (hook_) UnhookWindowsHookEx(hook_);
    hook_ = nullptr;
    current_.store(nullptr);
  }

  void reinstall(WPARAM reason) {
    // The old hook may already be gone (Windows removed it); unhooking it then just fails.
    if (hook_) UnhookWindowsHookEx(hook_);
    {
      std::lock_guard lock(mutex_);
      matcher_.resetHeld();
    }
    hook_ =
        SetWindowsHookExW(WH_KEYBOARD_LL, &Win32KeyHook::hookProc, GetModuleHandleW(nullptr), 0);
    const QString why = reason == kSlowCall ? QStringLiteral("a slow key event")
                        : reason == kUnlock ? QStringLiteral("a session unlock")
                                            : QStringLiteral("a resume from sleep");
    postLog(hook_ ? QStringLiteral("Hotkeys: keyboard hook installed again after %1").arg(why)
                  : QStringLiteral("Hotkeys: keyboard hook lost after %1 and could not be "
                                   "installed again")
                        .arg(why));
  }

  // A hidden top-level window (a message-only one gets no broadcasts) for WM_POWERBROADCAST and
  // WM_WTSSESSION_CHANGE. Never shown, so no program lists it.
  void createWindow() {
    static const wchar_t* const kClass = L"waku.keyboard-hook";
    WNDCLASSW cls = {};
    cls.lpfnWndProc = &Win32KeyHook::windowProc;
    cls.hInstance = GetModuleHandleW(nullptr);
    cls.lpszClassName = kClass;
    RegisterClassW(&cls);  // fails harmlessly when a previous hook thread registered it
    window_ = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                              GetModuleHandleW(nullptr), nullptr);
    if (window_) WTSRegisterSessionNotification(window_, NOTIFY_FOR_THIS_SESSION);
  }

  void destroyWindow() {
    if (!window_) return;
    WTSUnRegisterSessionNotification(window_);
    DestroyWindow(window_);
    window_ = nullptr;
  }

  static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_WTSSESSION_CHANGE && wParam == WTS_SESSION_UNLOCK) {
      PostThreadMessageW(GetCurrentThreadId(), kReinstall, kUnlock, 0);
    } else if (message == WM_POWERBROADCAST && wParam == PBT_APMRESUMEAUTOMATIC) {
      PostThreadMessageW(GetCurrentThreadId(), kReinstall, kResume, 0);
    }
    return DefWindowProcW(hwnd, message, wParam, lParam);
  }

  static LRESULT CALLBACK hookProc(int code, WPARAM wParam, LPARAM lParam) {
    if (code == HC_ACTION) {
      if (Win32KeyHook* self = current_.load()) {
        if (self->onKey(wParam, *reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam))) return 1;
      }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
  }

  // Hook thread. True: swallow the key.
  bool onKey(WPARAM message, const KBDLLHOOKSTRUCT& key) {
    const auto started = std::chrono::steady_clock::now();
    HookKeyEvent event;
    event.virtualKey = key.vkCode;
    event.down = message == WM_KEYDOWN || message == WM_SYSKEYDOWN;
    event.injected = (key.flags & LLKHF_INJECTED) != 0;
    event.modifiers = heldModifiers();
    HookDecision decision;
    {
      std::lock_guard lock(mutex_);
      decision = matcher_.onKey(event);
    }
    if (decision.mask) sendMaskKey();
    if (decision.pressedId > 0) postPressed(decision.pressedId);
    if (std::chrono::steady_clock::now() - started > slowCall_) {
      PostThreadMessageW(GetCurrentThreadId(), kReinstall, kSlowCall, 0);
    }
    return decision.swallow;
  }

  static void sendMaskKey() {
    INPUT inputs[2] = {};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = kMaskKey;
    inputs[1] = inputs[0];
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
  }

  // Any thread: the GUI thread runs it if this backend still exists then.
  void postPressed(int id) {
    QCoreApplication* app = QCoreApplication::instance();
    if (!app) return;
    QMetaObject::invokeMethod(
        app,
        [this, alive = alive_, id] {
          if (*alive) emitPressed(id);
        },
        Qt::QueuedConnection);
  }

  static void postLog(const QString& line) {
    QCoreApplication* app = QCoreApplication::instance();
    if (!app) return;
    QMetaObject::invokeMethod(app, [line] { qInfo().noquote() << line; }, Qt::QueuedConnection);
  }

  static std::atomic<Win32KeyHook*> current_;  // the one installed hook of the process

  std::mutex mutex_;
  KeyHookMatcher matcher_;  // under mutex_
  std::thread thread_;
  std::atomic<DWORD> threadId_{0};
  HHOOK hook_ = nullptr;                                        // hook thread only
  HWND window_ = nullptr;                                       // hook thread only
  std::chrono::steady_clock::duration slowCall_{};              // hook thread only
  std::shared_ptr<bool> alive_ = std::make_shared<bool>(true);  // read on the GUI thread only
};

std::atomic<Win32KeyHook*> Win32KeyHook::current_{nullptr};

}  // namespace

std::unique_ptr<HotkeyBackend> makeWin32KeyHookBackend() {
  return std::make_unique<Win32KeyHook>();
}

}  // namespace waku::kernel
