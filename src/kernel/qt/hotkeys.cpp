#include "kernel/qt/hotkeys.h"

#include <QDebug>
#include <QStringList>
#include <exception>

#include "kernel/qt/key_names.h"
#include "kernel/qt/live_desktop.h"

namespace waku::kernel {

std::optional<HotkeyCombo> parseHotkey(const QString& keys) { return parseHotkeyCombo(keys).combo; }

Hotkeys& Hotkeys::instance() {
  static Hotkeys hotkeys;
  return hotkeys;
}

Hotkeys::~Hotkeys() { clear(); }

void Hotkeys::resolveBackend() {
  if (resolved_) return;
  resolved_ = true;
  if (!liveDesktop(QStringLiteral("hotkeys"))) return;
  backend_ = makeWin32HotkeyBackend();
  if (backend_) backend_->setPressedHandler([this](int id) { dispatch(id); });
}

HotkeyBackend* Hotkeys::hookBackend() {
  // Only with a real RegisterHotKey backend (a live desktop, hotkeys not disabled), or a test's.
  if (!hook_ && !hookForTests_ && backend_) {
    hook_ = makeWin32KeyHookBackend();
    if (hook_) hook_->setPressedHandler([this](int id) { dispatch(id); });
  }
  return hook_.get();
}

bool Hotkeys::active() {
  resolveBackend();
  return backend_ != nullptr;
}

Hotkeys::Handle Hotkeys::add(const HotkeyCombo& combo, std::function<void()> pressed,
                             bool takeOver) {
  resolveBackend();
  if (!backend_ || !pressed) return 0;
  auto slot = slots_.find(combo);
  if (slot == slots_.end()) {
    const int id = nextBackendId_;
    bool hooked = false;
    const RegisterResult result = backend_->registerKey(combo, id);
    if (result != RegisterResult::Registered) {
      HotkeyBackend* hook = takeOver && result == RegisterResult::Taken ? hookBackend() : nullptr;
      if (hook && hook->registerKey(combo, id) == RegisterResult::Registered) {
        hooked = true;
        qInfo().noquote() << "Hotkeys: the key combination (modifiers" << combo.modifiers << "key"
                          << combo.virtualKey
                          << ") is owned by Windows; taken over with the keyboard hook";
      } else {
        if (reported_.insert(combo).second) {
          qWarning().noquote() << "Hotkeys: the key combination (modifiers" << combo.modifiers
                               << "key" << combo.virtualKey
                               << (takeOver && result == RegisterResult::Taken
                                       ? ") is taken and the keyboard hook could not take it"
                                       : ") is taken by another program");
        }
        return 0;
      }
    }
    ++nextBackendId_;
    slot = slots_.emplace(combo, Slot{id, hooked, {}}).first;
  }
  const Handle handle = nextHandle_++;
  slot->second.handles.push_back(handle);
  handles_.emplace(handle, std::make_pair(combo, std::move(pressed)));
  return handle;
}

void Hotkeys::remove(Handle handle) {
  const auto found = handles_.find(handle);
  if (found == handles_.end()) return;
  const HotkeyCombo combo = found->second.first;
  handles_.erase(found);
  const auto slot = slots_.find(combo);
  if (slot == slots_.end()) return;
  std::erase(slot->second.handles, handle);
  if (slot->second.handles.empty()) {
    HotkeyBackend* owner = slot->second.hooked ? hook_.get() : backend_.get();
    if (owner) owner->unregisterKey(slot->second.backendId);
    slots_.erase(slot);
  }
}

bool Hotkeys::isTakenOver(Handle handle) const {
  const auto found = handles_.find(handle);
  if (found == handles_.end()) return false;
  const auto slot = slots_.find(found->second.first);
  return slot != slots_.end() && slot->second.hooked;
}

void Hotkeys::dispatch(int backendId) {
  for (const auto& [combo, slot] : slots_) {
    if (slot.backendId != backendId) continue;
    // Copied: a callback may remove its own shortcut.
    const std::vector<Handle> handles = slot.handles;
    for (const Handle handle : handles) {
      const auto found = handles_.find(handle);
      if (found == handles_.end()) continue;
      const std::function<void()> callback = found->second.second;
      try {
        callback();
      } catch (const std::exception& error) {
        qWarning().noquote() << "Hotkeys: shortcut failed:" << error.what();
      } catch (...) {
        qWarning().noquote() << "Hotkeys: shortcut failed";
      }
    }
    return;
  }
}

void Hotkeys::clear() {
  for (const auto& [combo, slot] : slots_) {
    HotkeyBackend* owner = slot.hooked ? hook_.get() : backend_.get();
    if (owner) owner->unregisterKey(slot.backendId);
  }
  slots_.clear();
  handles_.clear();
}

void Hotkeys::setBackendForTests(std::unique_ptr<HotkeyBackend> backend) {
  clear();
  reported_.clear();
  backend_ = std::move(backend);
  if (backend_) backend_->setPressedHandler([this](int id) { dispatch(id); });
  resolved_ = true;
  // A test's backend never brings the real hook along: a takeover then fails unless the test gives
  // a fake hook (setHookBackendForTests). No test may hook the user's keyboard.
  hook_.reset();
  hookForTests_ = true;
}

void Hotkeys::setHookBackendForTests(std::unique_ptr<HotkeyBackend> hook) {
  clear();
  hook_ = std::move(hook);
  hookForTests_ = true;
  if (hook_) hook_->setPressedHandler([this](int id) { dispatch(id); });
}

void Hotkeys::resetForTests() {
  clear();
  reported_.clear();
  backend_.reset();
  hook_.reset();
  hookForTests_ = false;
  resolved_ = false;
}

}  // namespace waku::kernel
