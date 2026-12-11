# leader_key

A leader key for waku, after [Leader Key for macOS](https://github.com/mikker/LeaderKey) (MIT).
The user presses one hotkey; an overlay lists the keys of the root group; each key runs an action
or opens a nested group (leader, `o`, `s`: open Slack). The engine lives in waku: the config file,
the key tree, the navigation state and running the actions, all tested. The overlay is drawn by
the QML shell.

Status: built (Order of work steps 1 to 5 in waku; step 6, the overlay, in the shell), and `url`
entries since. The "Later" types `command` and `waku` and the open points below are not built.

## What it gives QML

`import waku.services`, singleton `LeaderKey`:

| Member | What |
|---|---|
| `active` | true from `open()` until the overlay must go |
| `path` | the groups entered, root excluded: a list of `{ key, label }` (breadcrumbs) |
| `items` | the entries of the current group, in file order: `{ key, label, type, isGroup, count }` (`count`: entries of a group) |
| `screenName` | the `QScreen::name()` of the monitor of the window that was in front, else the one under the cursor; the shell shows the overlay there |
| `configPath`, `error`, `issues` | the file; why the last load failed (`""` when it did not); the skipped nodes (`actions[2].actions[0]: duplicate key 's'`) |
| `open()` | records the foreground window, resets to the root, sets `active`; while open, back to the root |
| `toggle()` | `open()` when closed, `cancel()` when open (what the leader `GlobalShortcut` calls) |
| `press(text, key, scanCode, modifiers)` | `text` is the typed text (`event.text`); `key` (`event.key`), `scanCode` (`event.nativeScanCode`) and `modifiers` serve the key fallback (see Decisions). A group: enter it. An action: close, then run it. Unknown: emit `rejected(text)` and stay |
| `back()` | up one group; at the root, `cancel()` |
| `cancel()` | close and give the focus back to the recorded window |
| `dismiss()` | close without restoring the focus (the overlay lost it to another window) |
| `reload()` | read the file now |
| signals | `rejected(text)`, `ran(label)`, `failed(label, reason)` |

A shell wires it in a few lines:

```qml
GlobalShortcut { name: "leader"; keys: "alt+k"; onPressed: LeaderKey.toggle() }

PanelWindow {
    visible: LeaderKey.active        // one per screen, filtered by LeaderKey.screenName
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive
    Item {
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape) LeaderKey.cancel();
            else if (event.key === Qt.Key_Backspace) LeaderKey.back();
            else LeaderKey.press(event.text, event.key, event.nativeScanCode, event.modifiers);
            event.accepted = true;
        }
    }
    // Repeater over LeaderKey.items, breadcrumbs from LeaderKey.path
}
```

## Config file

Leader Key's JSON, so a config stays shareable in shape. Read from Leader Key's
`UserConfig.swift` (main branch, 2026-11):

- The root is a group: `{ "type": "group", "actions": [ ... ] }`.
- A group: `key`, `type: "group"`, `label` (optional), `iconPath` (optional), `actions`.
- An action: `key`, `type`, `label` (optional), `value`, `iconPath` (optional).
- `type` is one of `group`, `application`, `url`, `command`, `folder`.

waku reads:

| `type` | v1 | `value` on Windows |
|---|---|---|
| `group` | yes | none; children in `actions` |
| `application` | yes | a Start menu id (`"Slack"`, `"Dev Tools/Beta"`), an app name, an AUMID, or a path to an `.exe` |
| `folder` | yes | a folder path; `%VAR%` and a leading `~` are expanded |
| `url` | yes | a URL with a scheme of two or more characters (`https://...`, `steam://open/friends`); the shell opens it with the scheme's handler. Without one: `failed(label, "not a URL: ...")` |
| `command` | later | kept in the tree, shown, not run: `failed(label, "not supported yet")` |
| `waku` | later | a `wakuc` line; waku's own type (see Later) |

- `label` missing: the app's name for `application`, the last path segment for `folder`, the key
  for a group (Leader Key shows `"Group"`; the key reads better in breadcrumbs).
- `iconPath` is read and ignored in v1. The overlay can show the app icon through
  `image://appicon/<id>` instead.
- `key` in v1 is one printable character, case-sensitive (`"o"` and `"O"` differ), or a key name
  as in `kernel/qt/key_names.cpp` (`space`, `tab`, `enter`, F-keys, arrows), matched through Qt's key
  code (see Decisions). Leader Key writes special keys through its `KeyMaps.text`, whose names are
  not mapped to those yet (open point).
- macOS values (`/Applications/Safari.app`) do not resolve on Windows; such a node loads and fails
  when run. Shareable means the shape and the keys, not the values.

**Where.** `leader.json` in the config home (`--config-home`, else `WAKU_CONFIG_HOME`, else
`%USERPROFILE%\.config\waku`), next to `keys.conf`: the lookup `wakukeys` uses
(`keymap/design.md`). No file: the tree is empty, `error` says so and `open()` still shows the
overlay with that message. waku never writes the file.

**Load rules** (the same as `keys.conf`):

- A file that cannot be read, is not JSON, or whose root is not a group leaves the previous tree
  and sets `error`. A first load that fails leaves an empty tree.
- A bad node (no `key`, unknown `type`, `value` missing, a key already used in its group) is
  skipped with an `issues` entry and its JSON path; the rest loads. The first of two equal keys
  wins.
- Reload on change: a debounced watch of the file and its folder (an editor that saves by rename
  drops the watch on the file). The shell's own watcher does not help: it rebuilds the shell only
  for `*.qml` and `qmldir` changes (`ShellHost::configHomeChanged`), so a `leader.json` save
  reloads nothing today. An unchanged text does nothing. A reload while the overlay is open
  applies after it closes.

## Decisions

- **Not in `wakukeys`.** It registers keys with `RegisterHotKey` (`kernel::Hotkeys`), which takes
  fixed combinations only; a free key sequence needs a low-level keyboard hook, which
  `keymap/design.md` lists as not built. It has no UI either. The overlay owns the keyboard while
  it is open, so the keys after the leader are plain key events in a focused Qt window and need
  neither a hook nor registration.
- **The leader key is a `GlobalShortcut` in the shell** (`host/qml/global_shortcut.h`). waku
  itself then receives the `WM_HOTKEY`, so Windows lets it take the foreground; no pipe hop, no
  `AllowSetForegroundWindow`. A `keys.conf` binding (`waku:shortcut leader`) also works: the keys
  daemon sends `shortcut leader` on the pipe. But the daemon calls `AllowSetForegroundWindow` for
  the bar only before `surface show|toggle` (`keymap_daemon.cpp`, and `wakuc` `main.cpp`); whether
  a `shortcut` from the daemon may take the focus is to be tested, and if not, the daemon's
  `waku:shortcut` gets the same call.
- **The overlay takes the focus at once.** A window with `WlrKeyboardFocus.Exclusive` that is
  shown calls `requestActivate()` and `forceForegroundFocus` (`ShellHost::windowShown`,
  `kernel/win32/window_focus.h`). So the hints show at once. A delay (Leader Key's
  `cheatsheetDelayMS`, 2000 ms by default) would be a `hintDelayMs` property the overlay reads to
  draw only a small marker first; not in v1.
- **The window in front is recorded in `open()`,** before `active` changes and so before the
  overlay is shown (both happen in the shortcut's `onPressed`). `cancel()` and a failed action
  give it the focus back with `forceForegroundFocus`, when it still exists. Without that Windows
  picks the next window in z-order, which is often not the one the user came from.
- **Actions run after the overlay closes,** so the app being started or raised gets the focus and
  the overlay does not take it back.
- **Applications: activate, else launch.**
  1. An `.exe` path: raise its top window by executable name; else `ShellExecuteEx` the path.
  2. Otherwise `AppsService.byId(value)`, else `AppsService.heuristicLookup(value)`. A Store app:
     `AppsService.launch(id)`, which already raises a running one (`activateAppByAumid` in
     `apps/win32/launch_win.cpp`). A shortcut: raise the top window of `startupClass + ".exe"`
     (the target's file name); else `AppsService.launch(id)`. `launch` alone would not do: for a
     shortcut it always runs `ShellExecuteEx` on the `.lnk`, a new process.
  3. Not in the catalogue: raise the window of that executable name, else open the name with
     `ShellExecuteEx`, which finds App Paths entries and execution aliases (`wt`,
     `wezterm-gui`). Only when the shell refuses: `failed(label, "no app named ...")`, the focus
     goes back.

  Going through `AppsService` keeps the launcher's frecency count right.
- **How the engine reaches `AppsService` (rule S2).** A feature includes only the root headers of
  its `DEPENDS`, and `AppsService` is in `apps/qml/`. The composition root joins them, as it
  already joins `Quickshell` to the host: `src/app/waku/leader_glue.h` sets
  `LeaderKeyService::setDefaults` (the config home, and a factory for an `AppDirectory` over the
  engine's `AppsService`, looked up on every call so a reload is followed) before the first load.
  The plan was the meta-object (`byId` by name); the glue is typed and checked by the compiler,
  and the feature needs no `DEPENDS apps`. Without the glue (tests, another host) there is no
  catalogue and only paths and shell names start. The engine sees the `AppDirectory` interface,
  so tests use a fake.
- **toggle() and open().** The `GlobalShortcut` calls `toggle()`: the leader key pressed again
  while the overlay is open closes it, as Leader Key does. `open()` while open goes back to the
  root.
- **Raising a window by executable moves to the kernel.** keymap's `activateWindow`
  (`keymap/win32/keymap_system_win.cpp`: `EnumWindows`, visible, unowned, titled, not a tool
  window; restore if minimized; `forceForegroundFocus`) and `processNamesMatch`
  (`keymap/window_match.h`) get a second user. The kernel test holds: two users (keymap,
  leader_key), no domain knowledge, changes for reasons outside either. They become
  `kernel/win32/window_activation.{h,cpp}` and `kernel/qt/process_names.{h,cpp}`; keymap calls
  them. `waku.exe` does not link `keymap` (`keymap/design.md`), so a `DEPENDS keymap` is not an
  option. Only the listing and the raise move: keymap's title fallback (`windowMatchesTarget`)
  stays in keymap, and the leader key matches the executable only, so a browser tab titled
  "Slack" is never raised for Slack.
- **The file watcher moves to the kernel too.** `keymap::ConfigWatcher` (`config_watcher.h`,
  400 ms debounce, file and folder) gets its second user; it becomes `kernel/qt/config_watcher.*`.
- **Folders** open with `ShellExecuteEx` on the folder path (verb `open`, Explorer). A missing
  folder: `failed`, the focus goes back. Leader Key reveals the folder in its parent instead; waku
  does not: for a folder the user nearly always wants to go in.
- **Keys are text first, the key itself second.** `press()` gets `event.text`, so `o` is the key
  that types "o" on the user's layout, and Shift gives the capital, as in Leader Key. Escape and
  Backspace are handled by the shell (`Qt.Key_Escape`, `Qt.Key_Backspace`): Escape calls
  `cancel()`, Backspace `back()`.

  When `event.text` is empty or matches no entry of the current group, `press()` falls back to
  the key itself, in one of two ways:
  - **A key with no text** (F-keys, arrows, Enter, Tab, Space): Qt's key code (`event.key`) gives
    the name, as in `kernel/qt/key_names.cpp` (`Qt.Key_Left` → `left`, `Qt.Key_F5` → `f5`). No scan
    code is involved, so extended keys (an arrow and a numpad key share a scan code) need no
    handling.
  - **A letter or digit whose text does not match** (non-Latin layouts, dead keys): the scan code.
    QML's `KeyEvent` has no virtual key, so the shell passes `event.nativeScanCode` and the engine
    maps it with `MapVirtualKeyExW` (`MAPVK_VSC_TO_VK_EX`) in the overlay's own keyboard layout
    (`GetKeyboardLayout(0)` on the GUI thread). That is the layout `event.text` came from, so the
    text match and the fallback agree even with per-window input methods on. `VK_O` → `o`, with
    Shift `O`. The O key types `щ` on a Russian layout, but its VK stays `VK_O`. Letters and digits
    are never extended keys.
- **Esc closes at once; Backspace goes up one level, and at the root closes.** Esc ends the whole
  sequence, as it ends a pending one in vim. Focus lost to another window (a click outside,
  Alt+Tab) closes without restoring the focus.

  The shell calls `LeaderKey.dismiss()` when the overlay loses the focus. Not through the window's
  own `dismissOnBlur` (`qs_window.h:133`): that hides the window itself and leaves
  `LeaderKey.active` true, so `visible: LeaderKey.active` falls out of step. The engine has to hear
  about it.
- **Unknown keys do not close** the overlay: `rejected(text)` lets the shell shake or flash it.
- **Screen.** `screenName` is the monitor of the recorded window, so the overlay appears where the
  user works. See Tiling and focus for why this matters.

## Tiling and focus

The overlay does not disturb the tiler, but it blocks focused-window commands while open. Checked
against `features/tiling`:

- **The tiler ignores the overlay.** A window of waku's own process is ignored by the rules
  (`tiling_rules.cpp`, `ownProcess`), and the Foreground event only raises a window inside its
  stack when the model holds it (`TilingEngine`, event `Foreground`, `raiseInStack`). Showing the
  overlay does not retile.
- **Focused-window commands fail while it is open.** `actionableForeground` rejects a window of
  waku itself ("the focused window is not an application window"). The v1 actions do not need it.
  The later window actions must first give the focus back to the recorded window and then run the
  command (see Later).
- **The layout shown can jump.** `shownKey()` (the workspace whose layout `Tiling.currentLayout`
  shows) falls back to the focused window's monitor when that window is not tiled. With the
  overlay focused that is the overlay's monitor, so a layout switcher bound to it may show another
  monitor's layout while the overlay is open on a different screen. Showing the overlay on the
  recorded window's monitor (`screenName`) avoids it.

## Later (designed, not built)

All of these reuse what exists and fit the same `type`/`value` nodes.

- **`url`**: built. `LeaderSystem::open` (`ShellExecuteEx`, the `open` verb) on the URL, after a
  check that it has a scheme of two or more characters: Qt parses `C:\folder` with the scheme
  `c`, so one letter counts as a drive, not a scheme. Run after close, like an app.
- **`command`**: run hidden like a `keys.conf` command: `keymap::shellInvocation` and
  `kernel::startDetachedHidden` (`CREATE_NO_WINDOW`, output discarded, not waited for).
  `shellInvocation` moves to the kernel or a small shared helper then (second user). Shell choice:
  a top-level `"shell": "cmd" | "powershell" | "pwsh"` beside `actions` (unknown to Leader Key,
  ignored by it), default `powershell`, as in `keys.conf`.
- **waku actions** on the window that was in front: a new `type: "waku"` whose `value` is any
  `wakuc` line: `"tile layout bsp"`, `"tile toggle"`, `"desktop move 3"`, `"wallpaper next"`.
  Leader Key rejects this type, so a file that uses it no longer loads there; accepted, because
  waku is Windows-only. The wiki page says so. The engine closes the overlay, gives the focus back
  to the recorded window, waits for the foreground to be that window (one event loop turn,
  bounded), then hands the line to the bar's control handler in process. The composition root
  (`src/app/waku`) builds that handler (`host::makeControlHandler`) and passes a
  `std::function<QString(QString)>` to the service, so the feature never includes `host/` or
  `app/`. No pipe, no process.
- **`runGroup`** (Leader Key: a modifier on a group key runs all its actions) and **sticky mode**
  (a modifier keeps the overlay open after an action): left out of v1; `press()` already takes the
  modifiers, so both reuse that argument.

## Win keys through a low-level hook (done, Order of work step 2)

A `WH_KEYBOARD_LL` hook would let a binding take a combination Windows already owns
(`win+space`, `win+` letters), which `RegisterHotKey` refuses ("taken by another program").
Opt-in per binding; nothing changes for bindings that register today.

**Warning: rebinding a `win` key overrides Windows' own shortcut for as long as waku runs
(`win+space` stops switching the input language, for example). Only rebind one if you understand
what you are giving up; waku does not pass the key on to Windows.**

The work:

1. `kernel/win32/keyboard_hook.cpp`: `SetWindowsHookExW(WH_KEYBOARD_LL, …)` on its own thread
   with its own message loop, not the GUI thread: a slow frame there would delay every keystroke
   system-wide. The thread sleeps in `GetMessage` and wakes only per keystroke, so it costs no CPU
   at rest.

   Per `AGENTS.md` for a new thread: a comment at the owning class (`Win32KeyHook`) saying what
   each thread owns (the GUI thread the binding table; the hook thread only reads a snapshot and
   posts matches back) and how it stops, and a row in the threading table of
   `docs/architecture.md`. Stop sequence: the GUI thread posts `WM_QUIT` with `PostThreadMessage`;
   the hook thread calls `UnhookWindowsHookEx` and leaves its loop; the destructor joins it.
2. The callback only looks up (modifier state, VK) in a table built on the GUI thread, posts a
   match back, and returns 1 to swallow the key. Windows removes a hook that overruns
   `LowLevelHooksTimeout`, without notice, so no other work happens there.
3. Start menu mask: after a swallowed key with Win held, Win's key-up alone opens Start (Alt's
   opens the menu bar of a classic app). The hook injects a no-op key (an unassigned VK, as
   AutoHotkey's `#MenuMaskKey` does with `vkE8`) right when it swallows a combination with Win or
   Alt, so the system has seen another key before Win goes up, and it lets `LLKHF_INJECTED` events
   pass. The decisions are the pure `kernel/qt/key_hook_matcher.*`.
4. Registration: `RegisterHotKey` first; only an opt-in binding that fails with
   `ERROR_HOTKEY_ALREADY_REGISTERED` goes to the hook.

   Opt-in is a `!` before the combo, parsed by `kernel::parseHotkey` (one parser after Order of
   work step 1), so every user of it reads the same marker: `!win + space : start "" wt` in
   `keys.conf`, and `keys: "!win+space"` on the leader's `GlobalShortcut` (or
   `!win + space : waku:shortcut leader` in `keys.conf`). Keys inside `leader.json` never need it:
   the overlay holds the focus, so nothing there is registered.

   Two kernel changes carry it: the `!` is a flag beside the combination (`HotkeyParse::takeOver`,
   `Hotkeys::add(combo, pressed, takeOver)`), not in `HotkeyCombo`, because `HotkeyCombo` is the
   key's identity (hotkey slots, keymap's duplicate check) and `!win+space` is the same key as
   `win+space`; and `HotkeyBackend::registerKey` returns a `RegisterResult` (`Registered`, `Taken`,
   `Failed`) instead of a bare `bool`, so only `ERROR_HOTKEY_ALREADY_REGISTERED` (verified for
   `win+space` and `win+e` on build 26300) falls through to the hook. The hook backend is a second
   `HotkeyBackend` of `Hotkeys`, built on the first takeover; a test's fake backend never brings the
   real hook along.
5. Users: `kernel::Hotkeys`, so both `wakukeys` and the leader's `GlobalShortcut` get it;
   `keymap/design.md` drops it from "not built".
6. Tests: the matcher and the mask logic are pure and run with fakes; the hook itself is tested
   by hand.

Limits: no keys while an elevated window is in front (UIPI) unless waku runs elevated, so a
hooked leader does not fire over an admin terminal or Task Manager, while a `RegisterHotKey`
binding does; `win+l` and Ctrl+Alt+Del cannot be taken.

**Guards.** Every key press and release on the machine passes through the callback, and Windows
waits for its answer before the key goes on. A bug here breaks typing in every program, not only
waku's bindings. So:

- **A fast callback.** It only reads the table and posts a match to the GUI thread (work steps 1
  and 2 above); nothing in it can block or wait.
- **A silent removal is noticed.** Windows drops a hook that overruns `LowLevelHooksTimeout`
  without telling it. The hook thread times its own callback; after a call that ran past the
  timeout, and after a session unlock or a resume from sleep, it logs and installs the hook again.
  The exact signal is checked by hand during the work.
- **The real modifier state.** At each key the callback reads Win, Ctrl, Alt and Shift with
  `GetAsyncKeyState` instead of tracking presses and releases, so a release missed during the lock
  screen, a UAC prompt or a desktop switch cannot leave a modifier stuck (every Space turning into
  the leader).
- **Keys are never logged.** Only the binding that matched is logged; no key of an unmatched press
  is written anywhere.
- **Installed only when needed.** No `!` binding, no hook.
- **It fails safe.** When waku exits or crashes, Windows removes the hook with the process.
- **Debug the matcher, not the live hook.** A debugger paused in the callback freezes keyboard
  input on the whole desktop until the timeout.

## Layout

| File | Role |
|---|---|
| `leader_config.*` | Pure: JSON text to a tree and issues |
| `leader_navigator.*` | Pure: the current group, `press`, `back`, outcomes; Qt key codes to key names |
| `leader_actions.*` | Resolving and running a node through `LeaderSystem` and `AppDirectory` |
| `leader_system.h` | Those interfaces |
| `win32/leader_system_win.cpp` | Recording and restoring the foreground, `ShellExecuteEx`, the monitor of a window (`QWindowsScreen::handle()` is the `HMONITOR`), the scan-code mapping |
| `qml/leader_key_service.*` | The `LeaderKey` singleton; the watcher |
| `src/app/waku/leader_glue.h` | The config home and the `AppsService` adapter (composition root) |
| `testing/leader_fakes.h` | Fakes |
| `tests/test_leader_*.cpp` | `LeaderConfig`, `LeaderNavigator`, `LeaderActions`, `LeaderKeyService` |

New Windows APIs: `GetForegroundWindow`, `IsWindow`, `MonitorFromWindow`, `ShellExecuteExW`,
`MapVirtualKeyExW`, `GetKeyboardLayout`, all documented. No undocumented API. The watcher and
every action run on the GUI thread (`ShellExecuteEx` with `SEE_MASK_NOASYNC`). Open point: `apps`
moved its launches to a worker thread because a start an antivirus holds froze the shell; the
leader key still waits here, since a start the shell refuses must reach the caller as `failed`
(the focus goes back). One
new singleton, `LeaderKey`, with a row in `docs/architecture.md`.

## Order of work

1. Done: `refactor(kernel)`: one key parser. Move keymap's key-name table and `modifierForName`
   (`keymap/key_names.cpp`) to the kernel (`kernel/qt/key_names.*`). `kernel::parseHotkey` accepts both forms (`alt+e` and
   whkd's `alt + shift + oem_4`), the full key names, and keeps its own aliases `windows`, `super`,
   `meta`. keymap keeps only the whkd parts (blocks, `.shell`, comments) and builds its combos
   through the kernel. `GlobalShortcut` then gets every key keymap knows, and the hook's `!` marker
   has one parser to live in. Why two exist today: `parseHotkey` came from the wallpaper hotkey
   (moved to the kernel in `d53be3b`); keymap's was written later for the whkd syntax with "no
   kernel change" (`ea7681a`). The leader key makes the second user.
2. Done: `feat(kernel)`: the low-level hook and the `!` opt-in (Win keys through a low-level
   hook), with its guards, the takeover flag and `registerKey` reporting why it failed. Right after
   the parser merge, because `!` lives in that parser, and before the leader, so a shell can bind
   its leader as `!win+space`. It can be tried before any leader code with a combination Windows
   owns, `!win + space : start "" wt` in `keys.conf` (a free one like `win + y` registers normally
   and never reaches the hook).
3. Done: `refactor(kernel)`: move `ConfigWatcher`, `processNamesMatch` and window activation into
   the kernel; keymap uses them; its tests still pass.
4. Done: `feat(leader_key)`: config parser and navigator, with tests.
5. Done: `feat(leader_key)`: actions, the Windows system and the QML service, with tests; docs
   (`docs/architecture.md`, `docs/wiki/QML-reference.md`, a `leader.json` sample in
   `examples/config`); the scope in `tools/hooks/commit-msg` and `AGENTS.md`.
6. Shell side (outside waku): the overlay, the `GlobalShortcut`, a starter `leader.json`.

## Open points

- **Default leader key.** The engine has none; the shell sets it. The documented default, in the
  wiki and the samples, is `alt+k`: it registers with `RegisterHotKey`, needs no hook and overrides
  nothing of Windows. `alt+letter` opens menus in classic apps (`alt+f`, `alt+e`), but `k` is
  rarely a menu mnemonic. It must not clash with a combination the shell's `keys.conf` already
  binds. `!win+space` is a personal opt-in through the hook (Order of work step 2), never a
  default: it gives up Windows' input-language switch (see the warning there). Without the hook,
  `win+space` cannot be registered: `RegisterHotKey` refuses it and wakukeys logs "taken by another
  program" (modifiers 8, key 32), while `win+y` binds. Since the parser merge (step 1)
  `kernel::parseHotkey` takes every key name of the keys file, so `alt+oem_period` or
  `ctrl+oem_1` work too.
- **The overlay for a group** (the shell's side): a title line with breadcrumbs
  (`Leader › Open ›`, from `path` labels), then a grid of key caps with the label and, for a group,
  a `›` and the count; app entries with their `image://appicon` icon. A rejected key shakes the
  panel. `error` and `issues` show as a line at the bottom.
- **Leader Key's names for special keys** in `key` (`KeyMaps.text`): not read yet.
- **A `shortcut` sent by `wakukeys`** may not be allowed to take the foreground (see Decisions).
- **Elevated windows.** `forceForegroundFocus` back to an elevated window can fail (UIPI); the
  focus then stays where Windows puts it.
