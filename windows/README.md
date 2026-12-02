# Windows app

The Windows port of Subito: C++17, Qt 6.10.3 Widgets, libmpv. Plan, calls and checkpoints: `docs/windows-plan.md`.
Built and tested on the Mac; nothing is installed system-wide. So far: `Subito.exe --version` (W0), the core's show
state, key map, show files and path rules (W2b), its editor model, pictures and default set, folder import, crash
recovery, display roles and the small helpers (W2c), the playback engine and the output window, and `--drill` for
hardware run 1 (`HARDWARE-RUN-1.md`) (W1), the playing app: keys, covers, break screen, modes, quit, single
instance, display roles and the control window (W3), the editor and the picture inspector (W5).

## Build (on the Mac)

```sh
make win-lint   # clang-format check of windows/ (.clang-format)
make win-test   # native Mac build, QtTest, 90% line gate on windows/core
make win-run    # the native build on this Mac's screen, SHOW=<show> optional (main thread only)
make win-app    # cross build into build/windows/Subito/ (portable folder)
make win-zip    # build/Subito-<VERSION>-windows-x64.zip
make win-wine   # Subito.exe --version and the core's tests under Wine (see Wine)
```

`windows/build.sh lint | test | run | app | zip | tests` does the work inside a Nix shell; `windows/wine.sh` runs Wine.
Needs Nix and the network on the first run, which puts about 2 GB into `build/windows/` (1.1 GB of it Wine); later
runs reuse it.
Format a file with the pinned clang-format:
`nix shell github:NixOS/nixpkgs/<rev>#clang-tools --command clang-format -i <file>` (`<rev>`: see Pins).

- Cross build: Nix `pkgsCross.mingwW64` gcc 16.2 (msvcrt, mcfgthread threads), CMake and Ninja from Nix. Qt from
  `aqtinstall`: `win64_mingw` qtbase and `opengl32sw` (Qt's software OpenGL for a driver without one), `clang_64`
  qtbase as `QT_HOST_PATH` (its `moc` runs in the cross build), and `tools_mingw1310` only for its three runtime
  DLLs.
- Runtime split: Qt is built with MinGW 13.1 (posix threads), Nix's gcc with mcfgthread. The exe links its own C++
  runtime statically, and `libstdc++-6`, `libgcc_s_seh-1` and `libwinpthread-1` in the folder are Qt's own.
- Native build (`win-test`, never shipped): Xcode's clang, the same `clang_64` Qt, libmpv from Nix's
  `mpv-unwrapped`, coverage with Xcode's `llvm-cov`. Tests run with `QT_QPA_PLATFORM=offscreen`, except
  `tst_engine`: the offscreen platform has no OpenGL on macOS, so it runs on `cocoa` with offscreen surfaces only (no
  window, and `QT_MAC_DISABLE_FOREGROUND_APPLICATION_TRANSFORM` keeps it out of the Dock). It plays the clips of
  `make samples`, which `win-test` makes when they are missing, and reads the composed frames back.
- `win-zip` fails when any exe or DLL in the folder imports a DLL that is neither in the folder nor part of Windows.
  `vulkan-1.dll` (imported by libmpv) comes with the graphics driver.
- Name, ID and update repository come from `app.env`, the version from `VERSION`: CMake writes them into
  `appinfo.h` and the exe's version resource (Task Manager shows its FileDescription, the app name).
- `--version` writes to the inherited stdout. The exe is GUI subsystem, so in a console pipe or redirect it
  (`Subito.exe --version | more`) until W4 attaches to the parent console.

Pins: libmpv is shinchiro's `mpv-dev-x86_64-20261108-git-55d3feb45c.7z`, SHA-256 in `build.sh`, from the GitHub
release (kept about 30 days) or the SourceForge mirror. Wine is Gcenx `wine-devel-11.21-macos-x64.tar.xz`, SHA-256 in
`wine.sh`. Qt is pinned by version; `aqt` checks every archive against the mirror's SHA-256. Every Nix package comes
from one nixpkgs, `nixpkgs=github:NixOS/nixpkgs/<rev>` at the top of `build.sh`, today
`478c8314389ef60a6286b825d8ab363ab62f73bd` (nixpkgs-unstable of 2026-12-01). To bump it: take `locked.rev` from
`nix flake metadata github:NixOS/nixpkgs/nixpkgs-unstable --json`, set it in `build.sh`, run
`make win-lint win-test win-zip win-wine`, and name the new gcc, CMake and clang-format versions in the PR (a newer
clang-format can fail `win-lint` until the sources are reformatted).

## Layout

- `core/`: the C++ port of `Sources/CueCore`, QtCore only, one file pair per Swift file plus `json` (Foundation's
  JSONDecoder errors and JSONEncoder bytes) and `paths` (the Windows path rules). Swift's `throws` are C++ exceptions
  (`ShowError`, `KeyMapError`, `WriteError`); `ShowDocument::apply` returns `EditResult` or `EditRefusal` as Swift's
  `Result`. `LogoFile` lives in `slots.h`, which `models.h` includes last (Concert needs `SlotOverride`, the default
  set needs `Logo`). `tests/tst_vectors` replays `Tests/vectors` against it; `tests/tst_core` holds what a vector
  cannot carry (Qt drag formats, the random stress step, NaN, the set-aside name of a broken `slots.json` under a
  fixed `TZ`, the PowerShell form of the Claude Code command, the write guard that ignores case, `--mcp` hooks that
  are missing, refuse or throw, and the NFC name of a new show, which only NTFS can show: Qt on macOS stores every
  name decomposed, Wine lists names composed).
  - Complete since W2d but for `Rename` and the Mac-only parts (the converter, the `.mcpb` extension). `MCPServer`
    keeps its tools in `mcptools.cpp` (`MCPTools.swift`); Swift's `openFiles(showPath:)` is `showFiles`, as a member
    holds the injected `openFiles`. `CheatSheet` takes the chord label as a function: W3 names keys Ctrl and Alt, the
    vectors pass Swift's Cmd and Opt label. `Conversion` only picks the convertible clips. `Update::release` takes the
    platform: Windows offers `*-windows-x64.zip`, and a release without one is `noRelease`, so no badge.
- Read differently from Swift, on purpose: a time typed as hex (`0x10`) is refused; a log tail splits `\r\n` lines
  (Swift keeps a CRLF file as one line); a folder that cannot be listed is a missing show (`ShowError`), not the
  operating system's error; a relative default-set picture or `relativePath` target stays relative (Swift resolves it
  against the working folder; the app only hands in absolute paths). Drops are classified by Qt's MIME formats
  (`text/uri-list` for files, `text/plain` for a row) instead of macOS type identifiers. The `--mcp` write guard
  ignores case and NFC/NFD in paths, and a show found under another spelling goes to the trash and is replaced
  through its stored name; a new show file is named NFC; a show the trash hook cannot take is not written over
  (Swift writes over it); a missing `openFiles` hook refuses every write, a missing `check` hook or one that throws
  is a tool error, never a crash; `~name/` stays as written (Swift: that user's home). The Claude Code command is a
  PowerShell line: the path in double quotes, a backtick before `` ` ``, `$`, `"` and curly quotes, and `'--'` quoted,
  as npm's `claude.ps1` shim eats a bare `--` (checked with PowerShell 7.6 against a native `claude` and a `.ps1`
  shim; Windows PowerShell 5.1 not checked). Update links pass as GitHub writes them: Foundation percent-encodes a
  space or a non-ASCII letter, and refuses the whole answer for any link it cannot parse, the port only for an empty
  one.
- Kept as Swift does it, though odd: a folder import lists sub-folders named like clips (`01_x.mp4/`), as
  `contentsOfDirectory` does. `Recovery::plan` compares the show as spelled (plus the Windows case and NFC rule): the
  app standardizes the launch argument first (`StateFile.showPath` in `Sources/CueApp`: absolute, no dot segments, a
  folder becomes its movie file), which W3 ports with the app. `write_show` takes only the lowercase `.movie.json`
  and `.concert.json` suffixes. The cheat sheet names Mac fonts (`-apple-system`, `Menlo`); Windows falls back to
  Arial and monospace.
- JSON read differently from Foundation (`QJsonDocument`), all malformed input: a trailing comma is refused (Foundation
  accepts it), a duplicate key keeps the last value (Foundation the first), `-0.0` reads as `0`, an out-of-range number
  fails the file even in a key the app ignores, a lone surrogate escape is accepted, and a top-level string or number
  reads as "not valid JSON". In `keymap.json`, hex numbers (`seek:0x10`) are refused. `--mcp` request lines and the
  update answer read the same way (a trailing comma, a duplicate key, a lone surrogate); a request id that is a whole
  number written with an exponent (`1e18`) echoes as digits, one beyond 64 bits in 17 digits (Foundation: `1e+18`,
  all digits).
- `app/`: the Qt Widgets app (`Subito.exe`), `appinfo.h.in`, `app.rc.in`.
  - `engine/`: `MpvPlayer` (one libmpv core, `vo=libmpv`, every call async; `RestartMatcher` pairs each restart with
    its load or seek whichever of reply and restart comes first), `RenderHub` (one offscreen GL context in the app's
    share group: an mpv render context and a texture per core, rendered on the GUI thread when mpv says a frame is
    due, a fence after each frame that the drawing context waits on, `glFinish` without `GL_ARB_sync`),
    `Compositor` (base, cover picture with its 0.5 s fade, black cover), `OutputWindow`
    (`QOpenGLWindow`), `PreviewWidget` (`QOpenGLWidget`), `player.h` (`Player.swift` plus what the model reads back),
    `Engine` (plays the core's `Effect`s: a GO's cover change cuts, loads run last; clips and pictures open through
    `paths::existing()`, a missing one fails without reaching mpv; the break screen is title and countdown drawn
    into a texture once a second).
  - `platform/`: every Win32 call (`platform_win.cpp`): output placement in real pixels with logged corrections,
    move blocking, the 0.5 s topmost watchdog, `ClipCursor`, `SetThreadExecutionState`, the crash line, key details,
    refresh rates, power, sound device, the settings folder, the instance mutex and raising the running instance,
    the logout and shutdown reason, the built-in panel (`QueryDisplayConfig`), the key's own character, AltGr, and the
    system menu guard. `platform_mac.cpp` is the stub for the native test build.
  - The app (W3): `appmodel` (`AppModel.swift` without editor, preflight, recovery and Advanced view: keys to
    `ShowState` to the `Player`, notices, banners, the status line, pictures merged from the default set and the
    concert, output display pick), `keyinput` (the Windows key rules below), `settings` (`settings.json`),
    `displays` (screens to the core's `DisplayRoles`, the watcher that places the output), `controlwindow` (layout
    A), `strings` (`Texts`: the Hungarian and English table of `Strings.swift`).
  - The editor (W5), `AppModel.swift`'s edit mode: `editmode` (the model side, a friend of `AppModel`: edit mode,
    selection, press-twice delete and empty, drafts, drops, autosave through `ShowDocument` and `SlotSet`),
    `editlist` (the cue list while editing, and `DropTarget` for Explorer files on the playing list), `editorpanel`
    (header buttons, add bar, item inspector, the Unlock and Lock button, `EditField`), `inspector` (the picture
    inspector), `editstyle` (the control window's colours for these files).
  - The W1 harness, now only `--drill`: `drillwindow` (clips from a folder, a movie or the sample concert, read by
    the core loader and never written; Enter, Up, Down, Space, B, L, Shift+L, Left, Right, Alt+Left, Alt+Right, Home,
    Ctrl+Q twice), `drill` (the hardware run 1 steps; `Subito.exe --drill --list` prints them without opening
    anything), `options` (`options.txt` next to the exe: `border=1`, `inset=1`, `scaling=0`, `lang=en` for the drill,
    any other `key=value` goes to every mpv core; UTF-8 with or without a byte order mark, UTF-16 with one; a key mpv
    refuses is dropped with a warning in the log). Logs next to the exe until W4: `Subito.log` and one mpv log per
    clip player.
- Settings in `%APPDATA%\Subito\` (`settings.json`: language and output pick; `keymap.json`, written with the default
  keys on first launch; `slots.json`, written only by a picture change for Every concert, which first moves a broken
  file aside). One instance: the named mutex `Local\<BUNDLE_ID>`, taken before any window or file. The control
  window exists and is marked before the engine starts; a second launch looks for it for up to 2 s, brings it to the
  front and exits (when it finds nothing it says so and writes a line to the log).
- Keys (`keyinput`): Alt is Opt; Ctrl matches a chord written with Ctrl or with Cmd; two `keymap.json` entries that
  are one key after that (`Cmd+X` and `Ctrl+X`, whatever their actions) are reported like a broken map and the
  default keys work; AltGr (right Alt with the fake left Ctrl) and a held Windows key never make a chord, so Win+B
  or Win+Space never reach the show; numpad keys come by scan code,
  so `Num1` to `Num6` work with NumLock off and keypad digits never arm; Shift+1 reads `1` on any layout (the
  key's own character). Held keys never repeat. Alt+F4 and the close button ask like Ctrl+Q (press twice; concert:
  twice and a click on the banner); logout and shutdown are always refused with a reason Windows shows and never
  count as a press, so they never complete a pending quit; only after the operator's own presses quit do they go
  through.
  Alt+Space, Alt alone and F10 never open the system menu. Labels read Ctrl and Alt.
- W3 differs from the Mac app, on purpose: Open picks a `.concert.json`, a `.movie.json` or any clip of a clip folder
  (one Windows dialog cannot take a file or a folder); the Mac's `Delete` key is Backspace here and is labelled so;
  Ctrl+Alt+D shows "Advanced view" as the last key, the view itself comes in W6; every launch starts in rehearsal
  until W4's state file; a Windows Duplicate (clone) display is one screen to Qt, so mirroring is not reported until
  W4's system probe; logout and shutdown never count as a quit press (the Mac app treats them as one).
- W5 differs from the Mac app, on purpose: rows move by the list's own mouse tracking, not a system drag, because
  Windows runs a drag in a modal loop during which the show keys would not reach the app; + Movie picks a
  `.movie.json` or any clip of a clip folder, as Open does; a text field takes every key until Enter or Esc, Ctrl+Q
  and Alt+F4 included; + Clip and drops take MP4, MOV, M4V and the formats a folder import lists (MKV, WebM, AVI and
  the like, which libmpv plays), the Mac any movie type; the picture picker offers the image formats Qt decodes here;
  a `slots.json` that exists but cannot be opened (in use, no permission) is never moved aside: the picture change is
  refused and the status line says so (the Mac treats it as broken), and a broken one moved aside is named there.
- `tests/`: QtTest programs, one per area, run by `ctest` in the native build. `tst_editor` runs on the offscreen
  platform with real widgets: Enter, the arrows and Space typed in a field never reach the show, and every
  autosave case of `document.json` saved through the editor equals the Mac's bytes (`git diff --no-index` too).

## Wine

Gcenx Wine 11.21 (x86_64 through Rosetta) on macOS 27.2, private `WINEPREFIX` in `build/windows/wineprefix`, no
Mono or Gecko, display driver off (`winemac.drv` disabled), so nothing opens on the Mac's screen. `make win-wine`
fails on a download, checksum or Wine error; it prints "skipped" and passes only on a Mac without Rosetta. On exit it
stops this prefix's wineserver (`wineserver -k` with that `WINEPREFIX`), never another Wine. As of 2026-12-02:

| What | Under Wine | Checked by |
|---|---|---|
| Prefix creation | works, about 25 s on the first run | `make win-wine` |
| Console output: `Subito.exe --version` | works, prints `Subito <VERSION>` (CRLF) | `make win-wine` |
| Loading Qt6, the MinGW runtime, `libmpv-2.dll` and its imports | works (load-time imports of the exe) | `make win-wine` |
| GUI start without a display driver | Qt loads `qwindows.dll`, creates its windows on Wine's null driver, runs 15 s, no crash | by hand, W0 |
| GUI `--drill` without a display driver | runs 20 s, no crash; `CreateWindowEx` fails for every window, the log says "graphics failed"; the power and sound probes answer | by hand, W1 |
| `Subito.exe --drill --list` | works, prints the 13 steps | by hand, W1 |
| GUI start on the Mac's screen (`winemac.drv`) | not probed: it would open windows on the Mac | |
| OpenGL | no context without a display driver (`wined3d`: "Failed to create a window"), also with `QT_OPENGL=software` (`opengl32sw.dll`); with `winemac.drv` not probed | by hand, W0, W1 |
| libmpv `mpv_create`, playback | not reached: the engine starts only after an OpenGL context | by hand, W1 |
| Console-subsystem programs (QtTest) | `tst_vectors`, `tst_paths`, `tst_core` pass; QtTest logs stdout to the debugger without a console window, so they write a report file (`-o`) | `make win-wine` |
