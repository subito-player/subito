# Windows app

The Windows port of Subito: C++17, Qt 6.10.3 Widgets, libmpv. Plan, calls and checkpoints: `docs/windows-plan.md`.
Built and tested on the Mac; nothing is installed system-wide. So far: a window with the app name and version,
`Subito.exe --version` (W0), and the core's show state, key map, show files and path rules (W2b).

## Build (on the Mac)

```sh
make win-lint   # clang-format check of windows/ (.clang-format)
make win-test   # native Mac build, QtTest, 90% line gate on windows/core
make win-app    # cross build into build/windows/Subito/ (portable folder)
make win-zip    # build/Subito-<VERSION>-windows-x64.zip
make win-wine   # Subito.exe --version and the core's tests under Wine (see Wine)
```

`windows/build.sh lint | test | app | zip | tests` does the work inside a Nix shell; `windows/wine.sh` runs Wine.
Needs Nix and the network on the first run, which puts about 2 GB into `build/windows/` (1.1 GB of it Wine); later
runs reuse it.
Format a file with the pinned clang-format:
`nix shell github:NixOS/nixpkgs/<rev>#clang-tools --command clang-format -i <file>` (`<rev>`: see Pins).

- Cross build: Nix `pkgsCross.mingwW64` gcc 16.2 (msvcrt, mcfgthread threads), CMake and Ninja from Nix. Qt from
  `aqtinstall`: `win64_mingw` qtbase, `clang_64` qtbase as `QT_HOST_PATH` (its `moc` runs in the cross build), and
  `tools_mingw1310` only for its three runtime DLLs.
- Runtime split: Qt is built with MinGW 13.1 (posix threads), Nix's gcc with mcfgthread. The exe links its own C++
  runtime statically, and `libstdc++-6`, `libgcc_s_seh-1` and `libwinpthread-1` in the folder are Qt's own.
- Native build (`win-test`, never shipped): Xcode's clang, the same `clang_64` Qt, libmpv from Nix's
  `mpv-unwrapped`, coverage with Xcode's `llvm-cov`. Tests run with `QT_QPA_PLATFORM=offscreen`.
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
  (`ShowError`, `KeyMapError`, `WriteError`). `tests/tst_vectors` replays `Tests/vectors` against it.
- JSON read differently from Foundation (`QJsonDocument`), all malformed input: a trailing comma is refused (Foundation
  accepts it), a duplicate key keeps the last value (Foundation the first), `-0.0` reads as `0`, an out-of-range number
  fails the file even in a key the app ignores, a lone surrogate escape is accepted, and a top-level string or number
  reads as "not valid JSON". In `keymap.json`, hex numbers (`seek:0x10`) are refused.
- `app/`: the Qt Widgets app (`Subito.exe`), `appinfo.h.in`, `app.rc.in`.
- `tests/`: QtTest programs, one per area, run by `ctest` in the native build.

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
| GUI start on the Mac's screen (`winemac.drv`) | not probed: it would open windows on the Mac | |
| OpenGL | no context without a display driver (`wined3d`: "Failed to create a window"); with `winemac.drv` not probed | by hand, W0 |
| libmpv `mpv_create`, playback | not probed (W1) | |
| Console-subsystem programs (QtTest) | `tst_vectors`, `tst_paths` pass; QtTest logs stdout to the debugger without a console window, so they write a report file (`-o`) | `make win-wine` |
