# Windows app

The Windows port of Subito: C++17, Qt 6.10.3 Widgets, libmpv. Plan, calls and checkpoints: `docs/windows-plan.md`.
Built and tested on the Mac; nothing is installed system-wide. So far: `Subito.exe --version` (W0), the core's show
state, key map, show files and path rules (W2b), its editor model, pictures and default set, folder import, crash
recovery, display roles and the small helpers (W2c), the playback engine and the output window, and `--drill` for
hardware run 1 (`HARDWARE-RUN-1.md`) (W1), the playing app: keys, covers, break screen, modes, quit, single
instance, display roles and the control window (W3), preflight, crash recovery, logs, the output view modes,
`--check` and `--mcp` (W4), the editor and the picture inspector (W5), the key list, cheat sheet, Advanced view,
update check and Claude command (W6a), the release zip with its licences, pinned Qt archives, the tests zip and
the run 2 docs (W6b), and the installer (see Installer).

## Build (on the Mac)

```sh
make win-lint   # clang-format check of windows/ (.clang-format)
make win-test   # native Mac build, QtTest, 90% line gate on windows/core
make win-run    # the native build on this Mac's screen, SHOW=<show> optional (main thread only)
make win-app    # cross build into build/windows/Subito/ (portable folder)
make win-zip    # build/Subito-<VERSION>-windows-x64.zip
make win-setup  # build/Subito-<VERSION>-windows-x64-setup.exe, the installer of the same folder (see Installer)
make win-wine   # Subito.exe --version, the core's tests and the installer under Wine (see Wine)
make win-tests-zip  # build/Subito-<VERSION>-windows-x64-tests.zip, the core's tests for a Windows PC
```

`windows/build.sh lint | test | run | app | zip | setup | tests | tests-zip` does the work inside a Nix shell;
`windows/wine.sh` runs Wine.
Needs Nix and the network on the first run, which puts about 2 GB into `build/windows/` (1.1 GB of it Wine); later
runs reuse it.
Format a file with the pinned clang-format:
`nix shell github:NixOS/nixpkgs/<rev>#clang-tools --command clang-format -i <file>` (`<rev>`: see Pins).

- Cross build: Nix `pkgsCross.mingwW64` gcc 16.2 (msvcrt, mcfgthread threads), CMake and Ninja from Nix. Qt from
  the archives on download.qt.io (see Pins): `win64_mingw` qtbase and `opengl32sw` (Qt's software OpenGL for a driver
  without one), `clang_64` qtbase as `QT_HOST_PATH` (its `moc` runs in the cross build), and `tools_mingw1310` only
  for its three runtime DLLs.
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
- `--version`, `--drill --list`, `--check` and `--mcp` write to the inherited handles in binary mode (LF, never CRLF).
  The exe is GUI subsystem: started from a console with nothing redirected it has no handles, so it attaches to the
  parent's console (`AttachConsole`). cmd and PowerShell do not wait for a GUI exe, so the output lands after the
  prompt; for the exit code use `start /wait "" Subito.exe --check <show>` then `echo %ERRORLEVEL%` (cmd).

Pins: libmpv is shinchiro's `mpv-dev-x86_64-20261108-git-55d3feb45c.7z`, SHA-256 in `build.sh`, from the GitHub
release (kept about 30 days) or the SourceForge mirror. Wine is Gcenx `wine-devel-11.21-macos-x64.tar.xz`, SHA-256 in
`wine.sh`. Every Nix package comes from one nixpkgs, `nixpkgs=github:NixOS/nixpkgs/<rev>` at the top of `build.sh`,
today `478c8314389ef60a6286b825d8ab363ab62f73bd` (nixpkgs-unstable of 2026-12-01). To bump it: take `locked.rev` from
`nix flake metadata github:NixOS/nixpkgs/nixpkgs-unstable --json`, set it in `build.sh`, run
`make win-lint win-test win-zip win-wine`, and name the new gcc, CMake and clang-format versions in the PR (a newer
clang-format can fail `win-lint` until the sources are reformatted).

Qt is pinned by the path and SHA-256 of each of its four archives on download.qt.io (`qt_*` at the top of
`build.sh`: `clang_64` qtbase, `win64_mingw` qtbase and `opengl32sw`, `tools_mingw1310`). `qt_unpack` downloads an
archive with curl (download.qt.io, which redirects to a mirror, else ftp.fau.de), checks its SHA-256 and only then
unpacks it with 7zz; an archive off its pin is never unpacked. aqt is not used: it would unpack before any check of
ours, and its patches after unpacking (qmake prefix, `qt.conf`, pkg-config) do not matter to a CMake build. Each
install folder is removed before it is unpacked again and gets its stamp (`build/windows/qt/.mac-<version>`,
`.windows-<version>`, which covers `opengl32sw` too) only after the last archive, so a run stopped halfway starts
that folder over; the MinGW runtime folder is moved into place whole. The pins are the `.sha256` files on
download.qt.io (the source aqt trusts), and on 2026-12-02 each matched a second, independent download's bytes
through other mirrors. So they catch any later change to an archive, not a bad first fetch. Installs finished
before a pin change are not checked again; remove `build/windows/qt` to re-run them. To bump Qt, or to take an
archive Qt rebuilt under the same version:

1. List the new archives: `nix shell <nixpkgs>#aqtinstall --command aqt install-qt mac desktop <version> clang_64
   --archives qtbase --dry-run`, the same for `windows desktop <version> win64_mingw --archives qtbase opengl32sw` and
   `aqt install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310 --dry-run`. Each prints its path,
   `online/qtsdkrepository/...`.
2. Set `qt_version`, the `qt_*` paths and, from `https://download.qt.io/<path>.sha256`, the `qt_*_sha256` in
   `build.sh`.
3. Remove `build/windows/qt`, run `make win-zip` (it fetches and checks every pin), then
   `make win-lint win-test win-wine`, and update the Qt lines of `THIRD-PARTY.md`.

## Package and release

- `make win-zip`: one folder `Subito/` with the exe, the Qt DLLs (Network with its Schannel TLS backend
  `tls/qschannelbackend.dll`, for the update check's HTTPS), the MinGW DLLs, `libmpv-2.dll`, `opengl32sw.dll`,
  `platforms/`, `imageformats/` (GIF, ICO and JPG, named one by one), `show-files.md` (served by `--mcp`),
  `README.txt` (first steps in Hungarian and English: the installer, SmartScreen, the zip as the other way, Win+P
  Extend, the graphics driver behind `vulkan-1.dll`) and `LICENSES/` (`GPL-3.0.txt` copied from `LICENSE`, every
  file of `licenses/`, and `THIRD-PARTY.md` naming what the exe links in and the Qt, Mesa, MinGW, libmpv and NSIS
  builds, with their sources and licence files). `licenses/` holds the full notice texts the binaries need (LGPLv3,
  the GCC Runtime Library Exception, MCF Gthread, the mingw-w64 runtime and winpthreads notices, Mesa, LLVM and its
  regex code, Qt's EntryPoint: its copyright line above Qt's BSD-3-Clause text, NSIS for the installer and its
  `Uninstall.exe`), the rest unchanged from upstream; `THIRD-PARTY.md`
  names the archive and git tag each came from. A DLL or static library added to the build gets its line in
  `THIRD-PARTY.md` and its notice in `licenses/`.
- `make win-tests-zip`: one folder `Subito-tests/` with `tst_vectors`, `tst_paths` and `tst_core` as `make win-wine`
  runs them, `Tests/vectors` and `run-tests.cmd`, for hardware run 2 (`HARDWARE-RUN-2.md`): the path and NFC rules
  on real NTFS, which neither Wine nor the Mac has. A zip of its own, so the operator's folder holds only the app.
  `run-tests.cmd` (from `tests/run-tests.cmd.in`, CRLF in the zip) finds the app's `Subito` folder beside its own, or
  one level up as Explorer's Extract All lays the two zips out (`Subito-<v>-windows-x64\Subito` next to
  `Subito-<v>-windows-x64-tests\Subito-tests`), and prints which `Subito.exe` it uses
  (`tst_vectors` replays `mcp.json` through that `Subito.exe`), writes `tst_*-report.txt` next to itself, counts a
  test without a `Totals: ... 0 failed, 0 skipped` line or with a non-zero exit as failed, exits with that count, and
  waits for a key at the end unless started with `/nopause`. A double-click check on `%cmdcmdline%` broke on real
  Windows: its quotes ended the `if`, so the window closed at once.
- Bitrise: `release-windows` in `bitrise.yml` has no trigger until the owner adds the tag trigger in the Workflow
  Editor (after hardware run 3). It sources the Nix profile when `/nix` has one, installs Nix with the Determinate
  installer pinned to a tag only when `nix` is still missing, runs `make win-test win-zip win-setup` and deploys the
  zip and the Subito installer. Wine and hardware runs never run there. Not run yet (the owner starts Bitrise builds),
  so unverified; the Nix installer needs sudo, which the Bitrise macOS VMs are assumed to give without a password.
- Release (owner): first `rm -rf build/windows/qt` so the pinned Qt install runs, then `make win-zip win-setup`. Tag
  as for the Mac app. Then the sources `THIRD-PARTY.md` promises (`docs/windows-plan.md`, W7):
  `scripts/release-sources.sh --copyleft` fetches the 349 parts of `libmpv-2.dll` into `build/release/sources` and
  writes `build/release/Subito-X.Y.Z-windows-x64-copyleft-sources.tar`, only the rows whose licence is GPL, LGPL or
  MPL with no permissive choice (so not `FTL OR GPL` or `BSD-3-Clause OR GPL`; a crate's licence is the `license`
  of its `Cargo.toml`, and a crate without one stops the script) plus `qtbase-everywhere-src-<qt>.tar.xz`, and
  `build/release/Subito-X.Y.Z-windows-x64-SOURCES.tsv` (every part with its licence, exact revision and download
  link). It prints each part that names GPL, LGPL or MPL but stays out for a permissive choice (today `zstd`,
  `freetype2` and the crate `r-efi`). Upload them with the installer, the zip and the pinned libmpv archive:
  `gh release upload vX.Y.Z build/Subito-X.Y.Z-windows-x64-setup.exe build/Subito-X.Y.Z-windows-x64.zip
  build/release/Subito-X.Y.Z-windows-x64-copyleft-sources.tar build/release/Subito-X.Y.Z-windows-x64-SOURCES.tsv
  build/windows/download/mpv-dev-x86_64-20261108-git-55d3feb45c.7z`.
- `HU-PROOFREAD.md`: the Hungarian strings of this app that the Mac app does not have word for word, for the owner to
  proofread; not shipped.

## Installer

`make win-setup` packs the folder that `make win-zip` zips into `build/Subito-<VERSION>-windows-x64-setup.exe`, from
`installer/subito.nsi`: NSIS 3.12 (`makensis` from the pinned nixpkgs, native on the Mac), Modern UI 2, Unicode,
zlib. Name, ID, update repository and version come in as defines from `app.env` and `VERSION`. The portable zip stays
as the second download.

- Per user, no admin rights: `%LOCALAPPDATA%\Programs\Subito` (an earlier install's folder when there is one), a
  Start menu shortcut, a desktop shortcut (a box on the finish page, ticked; a silent install makes it), "Run Subito"
  on the finish page. Pages: the folder (Install), then finish. Hungarian when Windows' display language is
  Hungarian, else English.
- The folder: one that holds files but no `installed-files.txt` (the Desktop, Documents, a drive root) gets
  `\Subito` added, as NSIS installers do; when that one holds other files too, the installer says so and stays on
  the folder page (a silent run with that `/D` exits 2). So it never writes over, or later deletes, a file it did not
  put there.
- Registry: one key, `HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\<BUNDLE_ID>` (`DisplayName`,
  `DisplayVersion`, `DisplayIcon`, `InstallLocation`, `UninstallString`, `QuietUninstallString`, `URLInfoAbout`, no
  `Publisher`, `NoModify`, `NoRepair`, `EstimatedSize` in KB, and `DesktopShortcut` = 1 when the installer made the
  desktop shortcut), so Apps & features lists the app and runs its uninstaller. Nothing else: the app itself still
  never writes the registry, and the zip writes nothing at all.
- `installed-files.txt` in the install folder lists every file and folder the install put there (`build.sh` writes it
  from the folder: files, then each folder after its contents). The installer and the uninstaller act on a line only
  when it is a path inside the folder: an empty line, `..`, `:`, `*`, `?` or a leading `\` or `/` is skipped.
- Upgrade, installing over it: the new files go over the old ones first (`AllowSkipFiles off`: a file that cannot be
  written stops the install, a silent one exits 2), then the new list is written, then what the old list names and
  the new one does not is deleted, so a DLL a newer version dropped does not stay. A copy that fails leaves the old
  list and its files as they were.
- Uninstall: deletes what the list names (folders only when empty), then the list, `Uninstall.exe`, the Start menu
  shortcut, the desktop shortcut when `DesktopShortcut` marks it as the installer's, and the key. When a listed file
  cannot be deleted, it stops there: the list, `Uninstall.exe`, the shortcuts and the key stay, so Apps & features
  still lists it for another try, and the details say so (a silent run exits 2). A folder that still holds the
  user's own files stays, and the details say that too; the key goes, as nothing of the app is left. Neither the
  installer nor the uninstaller deletes the folder as a whole, and neither touches `%APPDATA%\Subito` (settings, key
  map, slots, state) or `%LOCALAPPDATA%\Subito\Logs`, which the uninstaller's page says.
- The desktop shortcut: made only where no `Subito.lnk` is on the Desktop yet, and then marked in the key; an upgrade
  deletes and remakes only a marked one. A `Subito.lnk` of the user's own is never replaced or deleted.
- Both refuse while Subito runs, before they change anything: they open the app's instance mutex
  `Local\<BUNDLE_ID>` as `instanceRunning` does (`platform_win.cpp`), and they try to open `Subito.exe` for writing,
  which Windows refuses while any process runs it, `Subito.exe --mcp` (Claude) included, which takes no mutex. Then
  they ask to quit Subito (Ctrl+Q twice), or Subito and Claude: Retry or Cancel; a silent run cancels and exits 2. A
  rename would not tell: a running exe can be renamed (checked under Wine against `--mcp`, as on Windows).
- `make win-setup` fails when a name in the folder is not ASCII or holds `*` or `?` (the installer reads the list in
  the ANSI code page, and NSIS's Delete takes wildcards), when the result is not a 32-bit PE (the NSIS stub is
  x86), or when it imports a DLL that is not part of Windows (`check_imports`; the stub adds `comctl32.dll`).
- zlib, not LZMA: LZMA makes the 0.5.0 installer 52 MB instead of 71 MB, but NSIS's LZMA module is under the Common
  Public License, whose terms ask for a "source available" statement; zlib keeps the installer to the zlib/libpng
  licence (`THIRD-PARTY.md`, `licenses/NSIS-COPYING.txt`).
- Silent: `Subito-<v>-windows-x64-setup.exe /S [/D=<folder>]` (`/D` last and without quotes), `Uninstall.exe /S`,
  which returns at once and goes on from a copy in `%TEMP%` (`Uninstall.exe /S _?=<install folder>` runs in place and
  returns its exit code, but cannot delete itself).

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
    platform: Windows offers `*-windows-x64-setup.exe`, else `*-windows-x64.zip`, and a release with neither is
    `noRelease`, so no badge.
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
  app standardizes the launch argument first (`StateFile::showPath`, from `Sources/CueApp/StateFile.swift`: absolute, no
  dot segments, a folder becomes its movie file). `write_show` takes only the lowercase `.movie.json`
  and `.concert.json` suffixes. The cheat sheet names Mac fonts (`-apple-system`, `Menlo`); Windows falls back to
  Arial and monospace.
- JSON read differently from Foundation (`QJsonDocument`), all malformed input: a trailing comma is refused (Foundation
  accepts it), a duplicate key keeps the last value (Foundation the first), `-0.0` reads as `0`, an out-of-range number
  fails the file even in a key the app ignores, a lone surrogate escape is accepted, and a top-level string or number
  reads as "not valid JSON". In `keymap.json`, hex numbers (`seek:0x10`) are refused. `--mcp` request lines and the
  update answer read the same way (a trailing comma, a duplicate key, a lone surrogate); a request id that is a whole
  number written with an exponent (`1e18`) echoes as digits, one beyond 64 bits in 17 digits (Foundation: `1e+18`,
  all digits).
- `installer/`: `subito.nsi`, the installer (see Installer).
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
  - Fit (first field test, 2026-12): no text sets the control window's width; the field log had "Unable to set geometry
    1947x1046" on a 1920 screen. Top bar, banners, LIVE and NEXT, the status line and display chips (160 px) end in
    "…", the show title giving way first; a transport key's label shrinks from 17 to 12 px before it is cut; the
    previews take the height there is, up to 16:9, down to 55 px (letterboxed), so the status line always shows.
    `tests/tst_window` holds the minimum to 1280x649 (a maximized window at 150% on 1920x1080 under Windows 11's
    taskbar) with long texts in rehearsal, editing and concert, less 12 px: a guess at how much taller Segoe UI's lines
    are than the Mac fonts the test runs with, not measured on Windows. Windows' text size setting (Accessibility)
    scales the system font and the title bar only: the control window's fonts are set in pixels, so it leaves them.
    A maximized window found outside its screen's work area after a restore, a screen or a scale change gets its
    maximized rectangle set again (the work area less the caption), never a restore or a show, so nothing flashes or
    takes the focus; twice at most, until a check finds it fitting. A display change never un-minimizes it.
    `control window:` log lines at start, on state, screen and scale changes, resizes (0.5 s coalesced), each refit
    decision (client against work area), `WM_DPICHANGED` and `WM_DISPLAYCHANGE`: state, frame, client, scale, screen,
    work area, dpi, minimum and Windows' own rectangles. A second launch prints the found window's state on stderr.
    After every placement a fullscreen output is raised over any new taskbar at once and again 100 ms later.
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
    refuses is dropped with a warning in the log). The drill logs next to the exe, `Subito.log`, where hardware run 1
    collects it.
- Settings in `%APPDATA%\Subito\` (`settings.json`: language and output pick; `keymap.json`, written with the default
  keys on first launch; `slots.json`, written only by a picture change for Every concert, which first moves a broken
  file aside). One instance: the named mutex `Local\<BUNDLE_ID>`, taken before any window or file. The control
  window exists and is marked before the engine starts; a second launch looks for it for up to 2 s, brings it to the
  front and exits (when it finds nothing it says so on stdout; it never writes the running instance's log).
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
  logout and shutdown never count as a quit press (the Mac app treats them as one).
- The safety parts (W4), after `AppModel.swift`, `PreflightRunner.swift`, `PreflightPanel.swift`, `StateFile.swift`,
  `Log.swift`, `Check.swift` and `MCP.swift`:
  - `preflightrunner`: `Probe::clip` is one libmpv core per file with no picture or sound out (`vo=null`, `ao=null`,
    `aid=no`, paused): playable means libmpv loaded it; size, rate and codec are the selected video track's demuxer
    values (codec names are libmpv's, `h264`, not FourCCs; only the log shows them); a video track whose decoder does
    not start is no video. They are read when the file has loaded: MP4, MKV, AVI, TS, WebM and raw H.264 all had
    them then (checked by hand, W4). Probes run on a thread pool and are kept per file; a new show probes again and
    stops the old show's probes. A file libmpv does not answer for within 10 s is not checked: amber `notChecked`,
    never a red dot, probed again at the next check (a new show, an edit, a picture change, a loop failing, the panel
    opening). An edit probes the clips it added and a picture change its file again, as on the Mac.
    `WindowsPreflight` adds the two rules without a Swift oracle (`tst_safety` pins them): that one, and a clip libmpv
    plays in any container but MP4, MOV and M4V is yellow `windowsOnly`, "plays here, not on the Mac app"; it leaves
    out the separate Spaces check, a macOS setting. The system probe: projector and mirroring from the watcher (a
    Windows Duplicate display is one screen to Qt, so two display paths on one source count as mirroring), the rate
    exact from the display path, the list from `EnumDisplaySettings` at the current size with Windows' whole numbers
    read as video rates (23 as 23.976, 59 as 59.94; inferred, run 2), power from `GetSystemPowerStatus`, sound to a
    display when the default endpoint's form factor is `DigitalAudioDisplayDevice` (HDMI or DisplayPort; inferred,
    run 2). Re-run on display changes, on `WM_POWERBROADCAST`, on the default sound device's change
    (`IMMNotificationClient`) and when the panel opens.
  - `preflightpanel`: the Mac panel on the status line's click, non-modal, no control takes keyboard focus; the
    Windows tick list (Do not disturb, Windows Update paused, black background on every display, backup rig ready),
    no converter (deferred) and no log button: "Copy logs to Desktop" is in the Advanced view, where the Mac keeps
    its log folder button. Cues that cannot play get a red dot in the list, in edit mode too.
  - `statefile`: `state.json` beside the settings, written on one writer thread after every command and every
    second; a snapshot not written yet is replaced by a newer one, so a slow disk never builds a queue, and the clean
    quit waits for at most the write in flight and its own. Launch plan, "Recovered. Was playing 02 at 1:14." until
    the first GO, "Recovery skipped after repeated crashes", and the mode restored on every launch, as on the Mac.
  - `log`: `%LOCALAPPDATA%\Subito\Logs\YYYY-MM-DD.log` (a new file after midnight), one synchronous write and flush
    per line from any thread, local `yyyy-MM-dd HH:mm:ss.zzz` stamps (the Mac writes ISO 8601 with the offset).
    `mpv-A.log` and `mpv-B.log` (the last run's clip players) sit there too. `.log` files older than 14 days go at
    launch. A file that cannot be opened is said once on stderr and in the panel and tried again 5 s later (the
    lines between are lost), never on every line. "Copy logs to Desktop" (Advanced view) copies the folder to
    `Subito logs <date> <time>` on the Desktop off the GUI thread; a copy that fails leaves no folder there. Then
    Windows' own `tar.exe` (System32, since Windows 10 1803) makes it one `Subito-logs-<date>-<time>.zip` and the
    folder goes; when tar fails, or runs past 60 s and is killed, the folder stays and no zip is left. Every name tar
    gets is relative and ASCII, as tar.exe reads its arguments in the ANSI code page and Explorer's zip refused the
    folder under an accented user name; the Desktop goes in as the working folder (UTF-16). The Mac build runs
    `/usr/bin/tar`, also bsdtar.
  - Output view (status line chips, rehearsal only, two clicks): Window floats on the control screen, titled,
    topmost, never activated, 40% of its width at 16:9; Off hides the window while the hub keeps rendering, so arming
    never waits. Neither clips the cursor nor runs the topmost watchdog, and the watcher stops placing the output
    until Fullscreen comes back. Every launch starts Fullscreen; concert forces it.
  - `headless`: `--check` and `--mcp` run before the instance check with a `QCoreApplication` (no window, no
    display), log to stderr only, and read `slots.json` and `state.json` without writing. `--mcp` hooks:
    `show-files.md` next to the exe; the check is `--check`'s; open files are `state.json`'s show while the instance
    mutex exists (a valid one naming no show: none), none when it does not; every write is refused when Windows
    cannot tell, or when the app runs and `state.json` is missing or broken (the Mac app reads that as nothing open);
    the old file goes to the Recycle Bin (`QFile::moveToTrash`), whose internal name (`$R...`) the result names, as
    it is the path a failed save restores from.
  - The `--mcp` texts name no platform since W4, in Swift and C++ alike: "the trash" (the tool description adds "the
    Trash on macOS, the Recycle Bin on Windows"), "missing from the app's files: rebuild or reinstall the app", and
    "Start it from the app itself, not from a bare build binary".
- W5 differs from the Mac app, on purpose: rows move by the list's own mouse tracking, not a system drag, because
  Windows runs a drag in a modal loop during which the show keys would not reach the app; + Movie picks a
  `.movie.json` or any clip of a clip folder, as Open does; a text field takes every key until Enter or Esc, Ctrl+Q
  and Alt+F4 included; + Clip and drops take MP4, MOV, M4V and the formats a folder import lists (MKV, WebM, AVI and
  the like, which libmpv plays), the Mac any movie type; the picture picker offers the image formats Qt decodes here;
  a `slots.json` that exists but cannot be opened (in use, no permission) or that a newer app wrote is never moved
  aside: the picture change is refused and the status line says so (the Mac does the same since #25), and a broken
  one moved aside is named there.
- The rest (W6a), after `KeysPanel.swift`, `Advanced.swift`, `AdvancedPanel.swift`, `UpdateChecker.swift` and
  `ClaudeConnect.swift`; `tests/tst_polish` pins it (offscreen widgets and clipboard, canned GitHub answers, never
  the network):
  - `keyspanel`: the `?` button at the end of the top bar opens the key list, the core's `CheatSheet::sections` in
    Windows names (Ctrl, Alt, `Num` in HU, `Keypad` in EN), closed by `?` again or its Close button; never focusable.
  - `advanced` and `advancedpanel` (Ctrl+Alt+D, owner only): output and refresh rate; memory, the working set, now
    and at launch; the last 20 GO times from key to switch (from the model's clock at the key press to the engine
    call; the Mac counts from the event's own time stamp); the stress runner (rehearsal only; Start first takes the
    focus from any text field; any key stops it and does nothing else; any click on the show, an edit, a file picker,
    the cheat sheet or key map button, or a text field taking the keys stops it, and the click still does its own
    action; the count field gives the keys back on Enter, Esc, a click elsewhere or a switch to another window);
    Cheat sheet (`cheatsheet.html` in the settings folder, written on every click, opened in the default browser),
    Open key map (Explorer with `keymap.json` selected), "Copy logs to Desktop"; the update check; the Claude Code
    command; the log tail (today's file, last 200 lines). Cheat sheet, Open key map and the update check are
    rehearsal only, as on the Mac; Copy logs and Copy take no focus and work in concert too.
  - `updatechecker`: GitHub's `releases/latest` of `UPDATE_REPO` over QtNetwork (https, 10 s transfer timeout, no
    redirect to a less safe scheme, `User-Agent: Subito/<version>`, an answer over 512 KB is malformed: past it the
    read buffer stalls the transfer until the timeout), 5 s after launch and on the button. The core's Windows rule
    offers `*-windows-x64-setup.exe`, else `*-windows-x64.zip`; a release with neither is "no usable release" and
    shows no badge. The top bar badge opens that link in the browser; the app downloads nothing. Concert sends
    nothing, aborts a check in flight and hides the badge. The zip needs `Qt6Network.dll` and
    `tls/qschannelbackend.dll` (Windows' own TLS).
  - `claudeconnect`: the core's PowerShell Claude Code command for this exe, labelled as a PowerShell command; Copy
    puts it on the clipboard. Refused, with "extract the zip first", when the exe runs under `%TEMP%` or in a folder
    named `*.zip` (Explorer's run from the zip): the Windows form of the Mac's `/Volumes` and AppTranslocation rule
    (`ClaudeSetup::isTemporaryLocation`). "Install in Claude Desktop" stays deferred.
- `tests/`: QtTest programs, one per area, run by `ctest` in the native build. `tst_editor` runs on the offscreen
  platform with real widgets: Enter, the arrows and Space typed in a field never reach the show, and every
  autosave case of `document.json` saved through the editor equals the Mac's bytes (`git diff --no-index` too).
  `tests/samples-check.json` is the Mac app's report of the samples
  (`build/Subito.app/Contents/MacOS/Subito --check build/samples/samples.concert.json`, exit 1) reduced with
  `jq -c '{exitCode: 1, cueKinds: [.findings[] | select(.cue != null) | [.cue, .kind]]}'`; `tst_safety` holds the
  native build to it, `make win-wine` the exe under Wine. Remake it when the samples change.

## Wine

Gcenx Wine 11.21 (x86_64 through Rosetta) on macOS 27.2, private `WINEPREFIX` in `build/windows/wineprefix`, no
Mono or Gecko, display driver off (`winemac.drv` disabled), so nothing opens on the Mac's screen, and no menu builder
(`winemenubuilder.exe` disabled), so a shortcut makes no Mac launcher. Wine links the prefix's Desktop to the Mac's;
the installer step makes it a folder of the prefix first. `make win-wine` fails on a download, checksum or Wine
error; it prints "skipped" and passes only on a Mac without Rosetta. On exit it stops this prefix's wineserver
(`wineserver -k` with that `WINEPREFIX`), never another Wine. As of 2026-12-02:

| What | Under Wine | Checked by |
|---|---|---|
| Prefix creation | works, about 25 s on the first run | `make win-wine` |
| Console output: `Subito.exe --version` | works, prints `Subito <VERSION>` (LF since W4's binary mode) | `make win-wine` |
| Loading Qt6, the MinGW runtime, `libmpv-2.dll` and its imports | works (load-time imports of the exe) | `make win-wine` |
| Qt Network and its Schannel TLS backend (`tls/qschannelbackend.dll`), the update check's HTTPS | `Qt6Network.dll` loads with the exe's imports once the app links it; the TLS plugin and HTTPS are not probed, the update check runs only in the GUI | |
| GUI start without a display driver | Qt loads `qwindows.dll`, creates its windows on Wine's null driver, runs 15 s, no crash | by hand, W0 |
| GUI `--drill` without a display driver | runs 20 s, no crash; `CreateWindowEx` fails for every window, the log says "graphics failed"; the power and sound probes answer | by hand, W1 |
| `Subito.exe --drill --list` | works, prints the 13 steps | by hand, W1 |
| GUI start on the Mac's screen (`winemac.drv`) | not probed: it would open windows on the Mac | |
| OpenGL | no context without a display driver (`wined3d`: "Failed to create a window"), also with `QT_OPENGL=software` (`opengl32sw.dll`); with `winemac.drv` not probed | by hand, W0, W1 |
| libmpv `mpv_create`, playback | probing works headless (`--check`); playback not reached: the engine starts only after an OpenGL context | `make win-wine`, W1 |
| `Subito.exe --check` of the samples | exit 1 and the finding kinds per cue of the Mac app's `make check` (`tests/samples-check.json`); the whole report equals the Mac's but for the show path as given | `make win-wine` |
| `Subito.exe --mcp` | the 11 `mcp.json` cases that reach no hook the vectors fake answer as the vectors through the exe's stdin, a CRLF line included (`tst_vectors`); the Recycle Bin path is not run | `make win-wine` |
| Console attach of the GUI exe | `wine cmd /c "Subito.exe --bogus"` prints the usage; `start /wait "" Subito.exe --bogus` sets `%ERRORLEVEL%` to 64 but Wine's bare console shows no text; whether Wine handed in the handles or the exe attached does not show, so the attach is for run 2 | by hand, W4 |
| Console-subsystem programs (QtTest) | `tst_vectors`, `tst_paths`, `tst_core` pass; QtTest logs stdout to the debugger without a console window, so they write a report file (`-o`) | `make win-wine` |
| The installer, silent | `/D` to a folder holding a file of its own and a `Subito` folder holding one: exit 2, nothing written. `/D=C:\subito-setup-test` holding `README.txt`: installs into `C:\subito-setup-test\Subito`; `Subito.exe --version` prints `Subito <VERSION>`; the key holds exactly its eleven values; Start menu and desktop shortcuts | `make win-wine` |
| Upgrades over it | a file the old list names and the new one does not goes, a file of the user's in the folder stays, no `.new` list is left; with `platforms/` unwritable (a failed copy): exit 2, the old list and its file stay, and the next upgrade finishes it | `make win-wine` |
| `Uninstall.exe /S` | with `tls/` undeletable: list, `Uninstall.exe`, Start menu shortcut and key stay; then: everything listed, both shortcuts and the key go, the folder stays for the user's file. `README.txt` beside it, a file in `%APPDATA%\Subito` and one in `%LOCALAPPDATA%\Subito\Logs` kept throughout | `make win-wine` |
| A `Subito.lnk` of the user's on the Desktop | the install leaves it and writes no `DesktopShortcut`; the uninstall leaves it | `make win-wine` |
| `Subito.exe --mcp` running from the install | the setup exits 2; `Uninstall.exe /S _?=` exits 2; both change nothing | `make win-wine` |
| The installer while the Subito GUI runs | the GUI on the null display driver holds the mutex: `setup.exe /S` exits 2 and installs nothing; `Uninstall.exe /S` leaves every file; with the app ended, both work | by hand |
| The installer's pages, language pick, SmartScreen, Apps & features | not probed: no display driver, Wine has no SmartScreen or Settings app | |
| `run-tests.cmd` of the tests zip | runs the three tests and counts failures: all passed, exit 0; with no `Subito` folder beside it, "1 of 3 failed", exit 1. It waits for a key unless started with `/nopause` | by hand, W6b |
