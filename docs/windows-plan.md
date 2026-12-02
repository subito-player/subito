# Subito for Windows: plan

Spec: `design.md`, `slots.md`, `show-files.md`. Rules: `development.md`. Drafted 2026-12-02 against main aa02e35
(v0.4.1). Goal: a Windows app with the Mac app's behaviour, built and tested from the Mac, Mac app kept as is.
Every choice marked (call) was made by the planner, with its reason and what flips it.

State (2026-12-02): W0 to W5 merged (PRs #13 to #22, each checkpoint's "Done" line); W6 in two branches, W6a app
features and W6b packaging, release workflow and docs; no hardware run result recorded here yet.

## Calls

1. **Stack: C++17 + Qt 6.10.3 Widgets + libmpv** (call). Reason: the spike's cross-build works on the Mac, its
   windows opened on real hardware, and Qt builds natively on macOS too, so most of the Windows app runs under test on
   the Mac. Licence: Qt LGPLv3 as DLLs, libmpv and its ffmpeg GPL (v3 enabled): both fit this GPLv3 repo. Flips to
   Rust + Slint only if Qt cannot hold the output fullscreen on hardware in any of the three engine paths below.
   Swift on Windows is out: no macOS to Windows cross SDK, it needs the Windows SDK and MSVC toolset.
2. **Engine: mpv render API (OpenGL) into textures, one compositor** (call), not the spike's `wid` child windows.
   Reason: covers, 0.5 s fades, loop logos, break text and both previews become one draw of shared textures; no
   native child windows, so the spike's mixed-DPI layer bug cannot happen; the same code runs on the Mac with pixel
   readback tests. Risk: Windows drivers treat a screen-sized OpenGL window specially (Qt "Fullscreen OpenGL Based
   Windows", QTBUG-47247). Hardware run 1 decides. Fallback order behind the same `Compositor` seam: D3D11 render
   API (in mpv 0.42 and the pinned build), then the spike's `wid` windows.
3. **Core: port CueCore to C++ (QtCore only), Swift stays the reference** (call). Reason: sharing Swift needs a
   toolchain that cannot be cross-built here plus a second C runtime in the zip. Drift guard: shared vectors, below.
4. **Tests: three tiers** (call). T1 native Mac build of the Qt code (core, engine, app model): every commit.
   T2 the real `.exe` under Wine (x64 through Rosetta): start-up, DLLs, paths, `--check`, `--mcp`. T3 hardware:
   only output, DPI, unplug, sleep, timing, real keys. No Windows VM: licence cost, no GPU, no real multi-monitor or
   DPI, so it answers nothing T1 to T3 leave open. Flips if Wine cannot start the exe and hardware runs run out.
5. **One exe; an installer and the portable zip** (call): `Subito.exe` is the app, `--check` and `--mcp`. No admin
   rights or bundled ffmpeg. The installer (NSIS, per user, added 2026-12-02 on the owner's call for regular users)
   writes one registry key, its `HKCU` uninstall entry for Apps & features; the app and the zip write none.
   Unsigned: SmartScreen "More info, Run anyway" is in the README. A signing certificate is a yearly cost; flips if
   the operator cannot get past SmartScreen or antivirus quarantines the exe.
6. **One `VERSION`, one tag** (call). The Windows installer and zip join a release only after hardware run 3.

## Facts (2026-12-02)

| Claim | Status |
|---|---|
| nixpkgs has no Wine for aarch64-darwin or x86_64-darwin (`wine64Packages`, `wineWowPackages` platforms) | verified, `nix eval` |
| Homebrew casks `wine-stable`, `wine@staging` are disabled since 2026-09-01 (Gatekeeper) | verified, `brew info` |
| Gcenx/macOS_Wine_builds 11.21 (2026-10-31) ships `wine-devel-11.21-macos-x64.tar.xz`, "Catalina and greater" | verified, GitHub API; W0 runs it, SHA-256 from the asset digest |
| Rosetta runs x86_64 code on the dev Mac (macOS 27.2) | verified, `arch -x86_64` |
| That Wine build runs Qt 6 and libmpv on macOS 27 | partly verified, W0: the exe loads Qt 6 and `libmpv-2.dll` and prints `--version`; Qt GUI start runs on Wine's null display driver; OpenGL and playback not probed (`windows/README.md`, Wine) |
| nixpkgs on aarch64-darwin: `pkgsCross.mingwW64` gcc 16.2, `aqtinstall` 3.3, `mpv-unwrapped` 0.42.0 | verified, `nix eval`; W0 builds with them, all from the binary cache |
| mpv 0.42.0 and the pinned shinchiro build (55d3feb45c) have `render_d3d11.h`; 0.41.0 does not | verified for the source and nixpkgs 0.42.0; disproved for the shinchiro `mpv-dev` archive, whose `include/mpv` lacks it (W0) |
| shinchiro builds ffmpeg with `--enable-gpl --enable-version3`, mpv with GPL on | verified, build recipe |
| No official Swift cross-compilation from macOS to Windows | search level, forum threads |
| `moc` from the Mac host Qt works in the MinGW cross build (the spike had no `Q_OBJECT`) | verified, W0 `make win-app` |
| Qt on Windows reports EDID vendor, model, serial; `opengl32sw` archive exists for `win64_mingw` | `opengl32sw` verified, `aqt list-qt`; EDID inferred, run 1 |
| The Bitrise macOS stack has no Nix; the Determinate installer works there | inferred, owner's first build |

## Layout, build, release

```
windows/CMakeLists.txt, build.sh, mingw-w64.cmake, wine.sh, .clang-format, README.md, README.txt, THIRD-PARTY.md
windows/core/     C++ port of CueCore, one file pair per Swift file, same names, QtCore only
windows/app/      Qt Widgets app; engine/ (mpv, compositor); platform/ (platform.h, platform_win.cpp, platform_mac.cpp)
windows/tests/    QtTest: tst_vectors, tst_paths, tst_engine, tst_app
windows/installer/ NSIS script of the installer (subito.nsi)
Tests/vectors/    shared JSON, read by Swift VectorTests and tst_vectors
```

- `platform_mac.cpp` is a test stub for the native build. That build is never shipped.
- Make targets (all through `windows/build.sh`, Nix shell, downloads pinned by SHA-256 into `build/windows/`):
  `win-lint` (clang-format check), `win-test` (native build, QtTest, 90% line gate on `windows/core` with
  `llvm-cov`, same smoke-alarm rule as CueCore), `win-app` (cross build to `build/windows/Subito/`), `win-zip`
  (`build/Subito-<VERSION>-windows-x64.zip`, fails on any DLL import that is neither in the folder nor part of
  Windows), `win-setup` (`build/Subito-<VERSION>-windows-x64-setup.exe`, the installer of the same folder),
  `win-wine` (T2), `win-run` (native dev run, main thread only), `vectors` (rewrite expected values from Swift).
- Name, ID, update repository come from `app.env`, version from `VERSION`, passed to CMake into a generated
  `appinfo.h` and the exe version resource. Icon: `.ico` from `design/logo/subito-dark.svg` at build time.
- Zip: `Subito.exe`, Qt6 Core, Gui, Widgets, OpenGL, OpenGLWidgets, Network DLLs, `platforms/qwindows.dll`,
  `tls/qschannelbackend.dll`, `imageformats/`, Qt's MinGW runtime DLLs, `libmpv-2.dll`, `opengl32sw.dll`,
  `show-files.md`, `README.txt`, `LICENSES/` (GPLv3, LGPLv3, `THIRD-PARTY.md` naming the exact Qt and mpv sources).
- Bitrise: W6 adds a `release-windows` workflow to `bitrise.yml` with no trigger (Nix install if missing,
  `make win-test win-zip win-setup`, zip and installer to the deploy dir). The owner adds the tag trigger in the
  Workflow Editor. T2 and T3 never run in CI. A Linux stack would be cheaper: flip when macOS minutes matter.
- Release (owner): tag as today, then `gh release upload vX.Y.Z` the installer, `build/Subito-X.Y.Z-windows-x64.zip`,
  the pinned `mpv-dev` archive (the exact binary, the upstream download expires), and the copyleft sources tar and
  `SOURCES.tsv` of `libmpv-2.dll` (W7), as `THIRD-PARTY.md` promises.

## Drift guard

Swift is the oracle. A vector file is `{ "cases": [{ "name", "input", "expected" }] }`. People write `input` only;
`make vectors` runs it through CueCore and writes `expected`. Swift `VectorTests` fails when a stored `expected`
differs from what CueCore computes, so a Mac behaviour change cannot merge without regenerating; `tst_vectors`
replays the same files against the C++ core, so the regenerated file fails `make win-test` until the port follows.

- Files: `showstate` (command scripts with times to effects and state, each scenario of `ShowStateTests`),
  `keymap`, `models` (show text to decoded form to saved text), `loader` (folder trees to cues), `document` (edits),
  `slots`, `preflight`, `recovery`, `update`, `clock`, `displayroles`, `misc` (the small files), `cheatsheet`,
  `checkreport`, `mcp` (request line to response line). Seeded random scripts: later, only if a drift bug slips past
  the scenarios.
- Paths in vectors use `$ROOT` and `/`. The C++ core keeps `/` inside and converts only at the OS and mpv boundary.
- The C++ JSON writer copies Foundation's layout (2 spaces, `"key" : value`, sorted keys, slashes unescaped, NFC,
  one trailing newline), so a show saved on either platform is the same bytes. If matching Foundation's quirks turns
  into a time sink, relax to semantic equality and say so in the PR.
- Rule added to `development.md` in W0: a core behaviour change ships its vector in the same PR; before a commit
  that touches `Sources/CueCore`, `Tests/vectors` or `windows/`, run `make lint test win-lint win-test`. Commit
  area `win`.
- UI strings are a hand-kept second table (`Strings.swift` cannot be extracted): a string change on one platform
  changes the other in the same PR.

## Windows rules (calls)

- Files: settings, `keymap.json`, `slots.json`, `state.json` in `%APPDATA%\Subito\`; logs in
  `%LOCALAPPDATA%\Subito\Logs\`, 14 days. Language and display pick in `settings.json`, never the registry.
- Keys: `keymap.json` is the same file on both platforms. `Opt` = Alt, `Cmd` and `Ctrl` = Ctrl; two entries that
  collide after that are reported like a broken map. AltGr (Ctrl+Alt from the right Alt key) never matches a chord.
  Keypad keys are found by scan code, so `Num1` to `Num6` work with NumLock off. Labels read Alt and Ctrl.
- Quit: Ctrl+Q, Alt+F4 and the close button all ask press-twice; logout and shutdown are refused
  (`WM_QUERYENDSESSION`, `ShutdownBlockReasonCreate`).
- Paths: read `/` and `\`, write `/` in relative paths. Absolute = drive letter, UNC, or a leading `/` (a Mac path:
  reported missing). When a name is not found, the folder is searched for an entry equal after NFC on both sides, so
  NFD names copied from a Mac still load. Path equality (write guard, recovery "same show") ignores case. `~` is
  `%USERPROFILE%`. Replaced files go to the Recycle Bin (`QFile::moveToTrash`).
- Console: the exe is GUI subsystem. `--check` and `--mcp` write to inherited handles in binary mode, attach to the
  parent console when started from a shell, and accept `\r\n` input.
- Playable means libmpv opens it. MKV, WebM, AVI play on Windows: preflight marks them yellow "plays here, not on
  the Mac app" instead of red.

## Parity

| Mac feature | Windows | CP |
|---|---|---|
| Output window, never key, shielding level | frameless topmost no-activate `QOpenGLWindow`, placed in real pixels, moves blocked in `WM_WINDOWPOSCHANGING` (`internalWinId`, never `winId`), 0.5 s topmost watchdog | W1 |
| Two players, GO with no black frame | two mpv cores, FBO textures, swap in one composed frame, ready = restart event plus a rendered frame | W1 |
| Hold last frame, parked GO, seek retry | `keep-open`, `hr-seek`, same core rules | W1, W3 |
| B, L, Shift+L, slot covers, 0.5 s fade, cut rules | compositor alpha, `ShowState.fadesCover` | W1, W3 |
| Loop logos and slots (muted, seamless, restart at 0) | one muted mpv core per loop file, `loop-file=inf`, paused at 0 until shown | W1, W3 |
| Break screen with countdown | text drawn into a texture once a second | W3 |
| Display roles, picker, unplug, replug | `DisplayRoles` port; built-in from `QueryDisplayConfig`; identity from EDID; hide on removal, re-show on return | W1, W3 |
| Sleep prevention, cursor guard, single instance | `SetThreadExecutionState`; `ClipCursor` to the control screen; named mutex, second launch raises the first | W1, W3 |
| Keys, `keymap.json`, numpad, last key shown | Windows rules above | W1 log, W3 |
| ARM, GO, park, seek, restart, auto-arm, digits | core port | W2, W3 |
| Rehearsal seek-back into the previous clip | vector `showstate`, engine loads in the free player and swaps on a ready frame | W2, W3 |
| Modes, press-twice banners, no modal dialogs | core port, banners | W3 |
| Mute rules, AUDIO ON badge with device name | mpv `mute` per core; device name and HDMI flag from the default WASAPI endpoint | W3, W4 |
| Control window layout A, LIVE and NEXT previews, markers, timers, button rows, focus-lost banner | Widgets, previews draw the shared textures | W3 |
| Output view Fullscreen, Window, Off | same | W4 |
| Preflight (clips, pictures, system, manual ticks), red dots | headless mpv probe; display, clone mode, power, Hz list, sound device; Windows tick list | W4 |
| Crash recovery, state file each second | core port; `taskkill /F` drill | W4 |
| Logs | file per day, synchronous, "Copy logs to Desktop" button | W1, W4 |
| `--check` | same JSON and exit codes | W4 |
| `--mcp` server, write guard | core port; "app running" = the mutex exists | W4 |
| Editor, picture inspector, drag and drop, autosave, new movie and concert, open folder | core port plus Widgets | W5 |
| HU and EN strings, live toggle | second table, per checkpoint | W3 to W6 |
| Cheat sheet, `?` key list | core port, opens in the browser | W6 |
| Advanced view (log tail, timings, modes, memory, stress) | same; Ctrl+Alt+D | W6 |
| Update check and badge | QtNetwork; asset `*-windows-x64-setup.exe`, else `*-windows-x64.zip`; no badge when the release has neither | W6 |
| Claude Code command with Copy | PowerShell line, double-quoted path | W6 |
| Operator checklist, rehearsal test | Windows sections in both docs | W6 |

Deferred, with reason:

- Concert kiosk (blocking Alt+Tab and the Win key): needs a low-level keyboard hook, which antivirus flags on an
  unsigned exe. Kept: fullscreen control window, focus-lost banner, topmost watchdog. Flips if run 2 shows the
  operator losing the keys.
- "Install in Claude Desktop" (`.mcpb`): cannot be verified without installing Claude Desktop on a borrowed
  laptop. README gives the config entry. Flips when a Windows machine with Claude Desktop is at hand.
- Converter: libmpv already plays what the Mac converts, and ffmpeg.exe would add about 100 MB. Flips if shows get
  prepared on Windows for the Mac.
- "Separate Spaces" check and the settings copy from the old bundle ID: Mac only, nothing to port.
- Code signing: cost, see call 5.

## Checkpoints

One branch and PR each, off `main`, merge order as numbered. W2 may be built in parallel with W1 (no shared files
beyond one `add_subdirectory` line each). Every PR: `make lint test win-lint win-test win-zip` green, `make win-wine`
green for whatever W0 marked as working, docs in the same PR.

Common brief for every implementer: read `docs/design.md`, `docs/slots.md`, `docs/show-files.md`,
`docs/development.md` and this file. C++17, Qt 6.10.3, no new dependency. Win32 calls only in
`app/platform/platform_win.cpp`. Comments one line, only for a non-obvious why. No em dashes. Every file ends with
one newline. HU and EN strings for everything you add. Never commit, never launch the app; tests may open offscreen
GL contexts. Report the commands you ran and their results.

### W0 `win-scaffold`: toolchain and tiers

- Scope: bring `build.sh` and `mingw-w64.cmake` from `archive/windows-spike:windows/spike/` into `windows/`;
  CMake with `core` (empty lib), `app` (window that shows name and version, one `Q_OBJECT` class so `moc` is
  proven), `tests` (one QtTest); native Mac configuration using aqt `mac clang_64` Qt and `nixpkgs#mpv-unwrapped`;
  Makefile targets; `.clang-format`; `wine.sh` fetching the pinned Gcenx tarball into `build/windows/wine/`
  (checksum, private `WINEPREFIX` under `build/`); `--version`; re-pin libmpv if the old archive is gone from both
  mirrors; `development.md` rule; this plan committed.
- Accept: `make win-lint win-test` pass. `make win-zip` then `unzip -l` shows the exe, Qt DLLs, `libmpv-2.dll`,
  `platforms/qwindows.dll`. `make win-wine` prints `Subito <VERSION>` from the exe. `make lint test` unchanged.
- If Wine fails to start: record the error in `windows/README.md` "Wine" table, make `win-wine` print "skipped" and
  exit 0, go on. The table lists what runs under Wine (console modes, GUI start, OpenGL, libmpv load).
- Hardware: none.
- Done: #13.

### W1 `win-output`: engine and platform seam, then hardware run 1

- Scope, `windows/app/engine/`: `MpvPlayer` (from the spike's `player.cpp`; `vo=libmpv`, `hwdec=auto-copy`,
  `keep-open=yes`, `hr-seek=yes`, `idle=yes`, no OSD or input, mute on; events: ready, ended from `eof-reached`,
  `time-pos`, `duration`), `RenderHub` (`Qt::AA_ShareOpenGLContexts`, an offscreen context that owns one
  `mpv_render_context` and one FBO per player, renders on the GUI thread from mpv's update callback), `Compositor`
  (base: clip A or B, image, loop, black; cover: black or picture with alpha; fade 0.5 s), `OutputWindow`
  (`QOpenGLWindow`, vsync, draws the shared textures), `PreviewWidget` (`QOpenGLWidget`), `Engine` with the eight
  methods of `Sources/CueCore/Player.swift` on local `types.h` copies of `Slot`, `Base`, `Cover`.
- Scope, `platform/`: output placement in real pixels with a logged correction when Windows disagrees; move
  blocking; topmost watchdog that logs the class of any window above; screen add and remove; `ClipCursor`;
  `SetThreadExecutionState`; crash line filter (from the spike's `main.cpp`); key logging with scan codes.
- Scope, app: the spike's control window on the new engine (clip list, Enter, Up, Down, Space, B, L, Shift+L with a
  loop logo, arrows, Home), log next to the exe, `options.txt` overrides (mpv options, `border=1`, `inset=1`,
  `scaling=0`), and `--drill`: a fixed list of steps shown on the control window, the owner answers Y or N, each
  answer is logged beside the numbers the app measured.
- Accept on the Mac (`tst_engine`, needs `make samples`): load reports ready and a non-black frame; across GO no
  composed frame is black and none shows the old clip after the swap; B cuts in one frame; logo alpha rises
  monotonically for 0.5 s and a GO during the fade cuts; end of file holds the last frame and reports ended; a
  parked clip reports ready only after its seek, and its first frame is the parked one; the loop restarts at 0.
- Hardware run 1 (owner), one sitting, drill steps: output fills the TV at mixed scaling (window and monitor
  rectangles logged); 30 GOs (key to swap, key to first new frame, frame-time histogram, dropped frames, GL renderer
  string); Alt+Tab, Win key, a notification, volume keys while a clip plays (flash or anything above the output:
  Y/N); the same with `border=1` if a flash was seen; B, L, loop logo fade; unplug and replug (blocked moves, hidden
  and restored times); cursor stops at the laptop edge; 15 minutes idle with no sleep; every key of the keyboard and
  numpad pressed once, NumLock on and off; EDID identity, Hz list, power and audio device as logged. Only if the
  picture flashes or stutters: run the rebuilt spike (`wid` path) from the same zip for comparison.
- Gate: flash-free and under 100 ms key to first frame, else W1b (`Compositor` on the D3D11 render API, run again).
- Done: #16 (the engine and the drill; the run 1 gate is the owner's).

### W2 `win-core`: C++ core and vectors

- Scope: `windows/core/` port of every CueCore file except `Rename` and the Mac-only parts of `Conversion` and
  `ClaudeSetup` (keep `codeCommand` in its PowerShell form); the Foundation-layout JSON writer; path rules from
  "Windows rules"; `Tests/vectors/*.json`; `Tests/CueCoreTests/VectorTests.swift` with its codec (test target
  only, CueCore untouched) and the `SUBITO_WRITE_VECTORS=1` rewrite mode behind `make vectors`;
  `windows/tests/tst_vectors.cpp`, `tst_paths.cpp` (separators, NFD lookup, case, drive and UNC, `~`).
- Port `ShowState` from `main` as it is when the branch starts, including the rehearsal seek-back scenarios.
- `--version` is app-side on Windows only; the `CheckCommand` port keeps the Swift rules (unknown `--` option = usage).
- May split by module (one concern per PR) if one PR gets too big to review.
- W2b (`win-core`, first slice): `ShowState`, `KeyMap`, `Models`, `ShowLoader` (decode, writer, load, flatten) and the
  path rules against `showstate`, `keymap`, `models`; `tst_vectors`, `tst_paths`, both also under Wine.
- W2c (`win-core2`): `ShowDocument`, `Slots`, ShowLoader's folder import and new concert, `Recovery`, `Clock`,
  `DisplayRoles` and the small files against `document`, `slots`, `loader`, `recovery`, `clock`, `displayroles`, `misc`,
  `models.json` cases for decoder errors and writer escapes; `tst_core` for what a vector cannot carry.
- W2d: `Preflight`, `CheatSheet`, `CheckCommand`, `CheckReport`, `MCPServer`, `MCPTools`, `Update`, `ClaudeSetup` and
  the cross-platform part of `Conversion` against `preflight`, `cheatsheet`, `checkreport`, `mcp`, `update`.
  `KeyChord.label` and `KeyMap.installDefault` go to W3 with its Alt and Ctrl names.
- W2d done: the core port is complete. Left for W4: `Check.report` (probes into `Preflight`), the yellow "plays here,
  not on the Mac app" finding for MKV, WebM, AVI, and the Recycle Bin wording of the `--mcp` texts (they name the
  macOS Trash and the `.app` bundle).
- Accept: `make vectors && git diff --exit-code Tests/vectors`; `make test` (count grows by the vector tests,
  CueCore gate unchanged); `make win-test` with the 90% gate on `windows/core`; `tst_vectors.exe` and
  `tst_paths.exe` under Wine if W0 marked console programs as working.
- Hardware: none.
- Done: #14 (Swift vectors), #15 (W2b), #17 (W2c), #18 (W2d).

### W3 `win-show`: the playing app

- Scope: `AppModel` (keys to `ShowState` to `Engine`, as `Sources/CueApp/AppModel.swift`), core types replace
  `engine/types.h`; open movie, concert or folder (picker and launch argument); key input per "Windows rules";
  pictures merge and all eight covers, refused presses with their notices; break screen; modes and banners; mute
  rules; quit flow and session-end refusal; single instance; display roles, picker, watcher; control window
  layout A without the editor (top bar, list, LIVE and NEXT with park scrub, progress with markers, timers, both
  button rows, last key, status line, focus-lost banner); engine side of seek-back.
- Key input maps Windows Ctrl to chords written with Ctrl or Cmd and reports chords that collide after that mapping;
  the core `KeyMap` stays Swift-identical. Clips and pictures open through `paths::existing()`, never a resolved path.
- Accept: `tst_app` with a recording fake engine: each key of the default map produces the effects the Swift app
  sends; Alt, Ctrl and AltGr mapping; colliding chords reported; roles from fake screen lists match
  `displayroles.json`; second instance exits. Main thread walks `rehearsal-test.md` steps 3.2 to 3.4 and 3.8 to
  3.11 on `make win-run`.
- Hardware: none (run 2).
- Done: #19; #20 gave the Mac app the same logout and restart rule.

### W4 `win-safety`: preflight, recovery, headless modes

- Scope: headless mpv probe (`vo=null`, `ao=null`: size, fps, codec, duration, audio) feeding `Preflight`;
  system probe (projector, clone mode, power, Hz, sound device, re-run on changes); panel with the Windows tick
  list (Do not disturb, updates paused, black background, old rig ready); red dots; state file each second off
  the GUI thread, launch plan, "Recovered" status; logs to `%LOCALAPPDATA%` with pruning and the copy button;
  output view modes; `--check`; `--mcp` with the mutex-based write guard.
- W4 owns moving replaced files to the Recycle Bin (`QFile::moveToTrash`) on the MCP write path; `ShowLoader::save`
  replaces in place.
- Accept: `Subito --check build/samples/samples.concert.json` on the native build: exit code and finding kinds per
  cue equal the Mac app's `make check` (compare with `jq`); `mcp.json` replayed through the real binary's stdin,
  natively and under Wine; `kill -9` on the dev run then relaunch shows black and "Recovered" (main thread).
- Hardware: none (run 2).
- Done: #22.

### W5 `win-editor`: editor and inspector

- Scope: edit mode (add clip, black, break, logo, movie; reorder by drag; delete press-twice; rename; brief,
  planned end, tail, break fields), drops from Explorer, autosave, new movie and concert, picture inspector with
  "Saved for", locked concert and unlock, typing banner (keys go to the field until Enter or Esc).
- Accept: edits already pinned by `document.json` and `slots.json`; `tst_app`: Enter in a text field never
  reaches GO, a live row cannot be moved or deleted, a drop starts editing only where the Mac app does. Main
  thread walks `rehearsal-test.md` step 5 and steps 3.8, 3.9 on `make win-run`; a show saved by the dev run opens
  unchanged in the Mac app (`git diff --no-index` on the files).
- Hardware: none (run 2).
- Done: #21.

### W6 `win-polish`: the rest, then hardware run 2

- Scope: finish both string columns; cheat sheet and `?` list; Advanced view with stress runner; update check;
  Claude Code command with Copy; icon and version resource; `README.txt` (extract first, SmartScreen, Win+P
  Extend, graphics driver note for `vulkan-1.dll`), README section, `THIRD-PARTY.md`; Windows sections in
  `operator-checklist.md` and `rehearsal-test.md`; `release-windows` workflow; `design.md` Port note replaced by a
  pointer here.
- Accept: `update.json` cases for the Windows asset rule; `make win-zip` import check; `bitrise validate` if the
  CLI is present; cheat sheet labels read Alt and Ctrl.
- Hardware run 2 (owner): the whole Windows section of `rehearsal-test.md` with the sample concert, then a real show
  folder copied from the Mac (accented names), `taskkill /F` recovery, second launch, logout refused, concert mode,
  HU text read through, 200-switch stress run. Bring back the copied logs folder.

### W7 `win-release`: fixes, soak, release

- Scope: fixes from run 2, each with a vector or a `tst_` test where it was logic.
- Hardware run 3 (owner): the fixed points again, 2-hour soak with memory flat in the Advanced view, 1000 stress
  switches.
- GPL source for `libmpv-2.dll` (owner, before the first release with the zip): the shinchiro recipe builds FFmpeg and
  most other libraries from their git heads, so its tag does not fix their commits; `scripts/release-sources.sh` pins
  each of the 349 parts at the commit of the 20261108 build. `scripts/release-sources.sh --copyleft` fetches them
  into `build/release/sources` and writes `build/release/Subito-<v>-windows-x64-copyleft-sources.tar`, only the rows
  whose licence is GPL, LGPL or MPL with no permissive choice (so not `FTL OR GPL` or `BSD-3-Clause OR GPL`; for a
  crate, the `license` of its `Cargo.toml`) plus `qtbase-everywhere-src-<qt>.tar.xz`, and
  `build/release/Subito-<v>-windows-x64-SOURCES.tsv`, every part with its licence, exact revision and download
  link. Both go on the release; the permissive parts only in the list.
- Then the owner: enable the Bitrise workflow, tag, upload the installer, the zip, the `mpv-dev` archive, the copyleft
  sources tar and `SOURCES.tsv`.
  This file gets a "Done" line.

## Risks

- GL render path on Windows hardware never ran; the spike proved `wid`. Worst case: one extra checkpoint (W1b) and
  one extra hardware run. The shinchiro `mpv-dev` archive has no `render_d3d11.h`: W1b takes it from the mpv source
  and must first check the DLL exports the D3D11 render API.
- Wine on macOS 27 under Rosetta is unproven for Qt 6 + GL + libmpv. If dead, T2 goes and the hardware runs carry
  start-up and DLL risk (modest: the spike already started on hardware).
- mpv renders on the GUI thread: UI stalls become video stalls. Run 1 frame-time log tells. Fix is a render thread.
- Up to 10 mpv cores (2 players + 8 loop pictures). Memory unmeasured until run 2.
- `make test` on Bitrise stays Swift-only; `win-test` runs there only once the owner enables the new workflow, so
  until then drift is caught locally.
