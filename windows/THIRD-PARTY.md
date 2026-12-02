# Third-party software in Subito for Windows

Subito is free software under the GNU General Public License v3.0 (`GPL-3.0.txt` in this folder). Its source, at the
tag of this release: https://github.com/subito-player/subito. The pinned archives named below are checked by SHA-256
in its `windows/build.sh`. The zip, and the install folder of `Subito-<version>-windows-x64-setup.exe`, which is the
same folder, also carry:

## Subito.exe

Built with Nix's MinGW-w64 cross compiler and linked statically with:

- GCC 16.2.0's `libstdc++` and `libgcc`: GPLv3 (`GPL-3.0.txt`) with the GCC Runtime Library Exception 3.1
  (`GCC-exception-3.1.txt`). Source: https://ftp.gnu.org/gnu/gcc/gcc-16.2.0/gcc-16.2.0.tar.xz
- MCF Gthread 2.5.1 (`v2.5-ga.1`), the compiler's thread library: LGPLv3 or later (`LGPL-3.0.txt`) with the GCC
  Runtime Library Exception 3.1, as its `MCF-Gthread-LICENSE.md` says. Source:
  https://github.com/lhmouse/mcfgthread/archive/refs/tags/v2.5-ga.1.tar.gz
- The mingw-w64 14.0.0 runtime (start-up code and C library glue): Zope Public License 2.1 and the further notices
  in `mingw-w64-runtime.txt`. Source:
  https://sourceforge.net/projects/mingw-w64/files/mingw-w64/mingw-w64-release/mingw-w64-v14.0.0.tar.bz2
- Qt's `EntryPoint` library from qtbase 6.10.3 (the `WinMain` start of a Qt app): BSD-3-Clause
  (`Qt-EntryPoint-BSD-3-Clause.txt`). Source: the qtbase link below.

winpthreads is not linked into the exe (its compiler uses MCF Gthread); the `libwinpthread-1.dll` in the folder is
Qt's, below.

## Qt 6.10.3

- Files: `Qt6Core.dll`, `Qt6Gui.dll`, `Qt6Network.dll`, `Qt6Widgets.dll`, `Qt6OpenGL.dll`, `Qt6OpenGLWidgets.dll`,
  `platforms/qwindows.dll`, `imageformats/qgif.dll`, `imageformats/qico.dll`, `imageformats/qjpeg.dll`,
  `tls/qschannelbackend.dll` (Qt Network's TLS backend on Windows' own Schannel, for the update check's HTTPS): Qt's
  qtbase module, the Qt Company's MinGW x64 build (`win64_mingw`), archive
  `6.10.3-0-202603310407qtbase-Windows-Windows_11_24H2-Mingw-Windows-Windows_11_24H2-X86_64.7z` from download.qt.io.
- Licence: GNU Lesser General Public License v3.0 (`LGPL-3.0.txt`, permissions added to `GPL-3.0.txt`).
- Replacing them: build Qt 6.10.3 (or a later Qt 6) from the source below with a MinGW compatible with Qt's own
  (MinGW 13.1, x86_64, posix threads, SEH), then copy your DLLs over the files of the same name in the Subito folder,
  all Qt files together. Subito uses only Qt's public API and checks no signature or checksum of its DLLs.
- Source: https://download.qt.io/official_releases/qt/6.10/6.10.3/submodules/qtbase-everywhere-src-6.10.3.tar.xz, also
  in the release's `Subito-<version>-windows-x64-copyleft-sources.tar` (see libmpv-2.dll).

## opengl32sw.dll

- Qt's software OpenGL for a graphics driver without one: Mesa 11.2.2 llvmpipe with LLVM 3.6.2 linked in, archive
  `6.10.3-0-202603310407opengl32sw-64-mesa_11_2_2-signed_sha256.7z` from download.qt.io.
- Licences: MIT and the other terms in `Mesa-license.html` (Mesa), University of Illinois/NCSA in
  `LLVM-LICENSE.txt` (LLVM), and the OpenBSD regex code LLVM carries, `LLVM-regex-COPYRIGHT.txt`.
- Source: https://archive.mesa3d.org/older-versions/11.x/11.2.2/mesa-11.2.2.tar.xz and
  https://releases.llvm.org/3.6.2/llvm-3.6.2.src.tar.xz

## MinGW runtime

- Files: `libstdc++-6.dll`, `libgcc_s_seh-1.dll` (GCC 13.1.0's runtime), `libwinpthread-1.dll` (mingw-w64 v11
  winpthreads), from Qt's MinGW 13.1.0 toolchain (MinGW-W64-builds, x86_64 posix seh msvcrt rt_v11 rev1), archive
  `13.1.0-202407240918mingw1310.7z` from download.qt.io. The Qt DLLs need them.
- Licences: GPLv3 with the GCC Runtime Library Exception 3.1 (GCC, `GCC-exception-3.1.txt`), MIT and BSD-3-Clause
  (winpthreads, `winpthreads.txt`). These DLLs and Qt's are built on the mingw-w64 v11 runtime, whose notices
  `mingw-w64-runtime.txt` holds too (v14 only adds a section).
- Source: https://ftp.gnu.org/gnu/gcc/gcc-13.1.0/gcc-13.1.0.tar.xz and
  https://sourceforge.net/projects/mingw-w64/files/mingw-w64/mingw-w64-release/mingw-w64-v11.0.0.tar.bz2

## libmpv-2.dll

- mpv as a library, shinchiro's mpv-winbuild-cmake build 20261108, archive
  `mpv-dev-x86_64-20261108-git-55d3feb45c.7z` (SHA-256
  `7c147cb7ceaba717414e782ef4398de728f679db6e86daaa8aeb175670cb7994`). mpv and FFmpeg are built with their GPL options
  (FFmpeg `--enable-gpl --enable-version3`), so the DLL as a whole is under the GNU General Public License v3.0
  (`GPL-3.0.txt`). FFmpeg and further libraries are linked in; the build recipe names each one.
- Corresponding source, attached to the GitHub release that carries this zip,
  https://github.com/subito-player/subito/releases:
  - `Subito-<version>-windows-x64-copyleft-sources.tar`: the source of every GPL, LGPL and MPL library inside the DLL
    (FFmpeg and mpv among them), of the build recipe, and of Qt Base (`qtbase-everywhere-src-6.10.3.tar.xz`).
  - `Subito-<version>-windows-x64-SOURCES.tsv`: all 349 parts of the DLL with their licence, exact revision and
    download link. The permissive parts (BSD, MIT, Apache, Zlib and the like) are listed there with exact links, not
    attached.
  - mpv itself is commit 55d3feb45c: https://github.com/mpv-player/mpv/tree/55d3feb45c3dda1afd02b3087d3463c57d6514f7;
    the build recipe is tag 20261108:
    https://github.com/shinchiro/mpv-winbuild-cmake/tree/bda10a2816ce9908d419b3f4b564227330457e76
- That release also carries the `mpv-dev` archive itself, because the upstream download expires. It is the binary
  this DLL comes from, not source.

## The installer and Uninstall.exe

- `Subito-<version>-windows-x64-setup.exe`, and the `Uninstall.exe` it writes into the install folder, are NSIS
  3.12's Unicode stub with its zlib compression module, the System plug-in (`System.dll`, unpacked to a temporary
  folder while they run) and the Modern UI 2 pages, icons and bitmap. The stub, the plug-in and the graphics are the
  binaries of NSIS's own Windows release `nsis-3.12.zip` (SourceForge), as the nixpkgs pinned in `windows/build.sh`
  fetches it; it builds only `makensis` from source.
- Licence: zlib/libpng (`NSIS-COPYING.txt`), the zlib module's too. The installer uses neither the bzip2 nor the LZMA
  module, whose terms that file also holds.
- Source: https://downloads.sourceforge.net/project/nsis/NSIS%203/3.12/nsis-3.12-src.tar.bz2 (SHA-256
  `f3ed7a8e4aa2cf4e8cf47d3b563a02559e0cb4934db2662b2f9661b824e2b186`)

## Licence texts in this folder

Each copied unchanged from the upstream release archive named, and checked against the same file at the git tag.

| File | From |
|---|---|
| `GPL-3.0.txt` | Subito's `LICENSE`, the same bytes as https://www.gnu.org/licenses/gpl-3.0.txt |
| `LGPL-3.0.txt` | https://www.gnu.org/licenses/lgpl-3.0.txt |
| `GCC-exception-3.1.txt` | MCF Gthread `v2.5-ga.1` (commit 061b185964), `licenses/gcc-exception-3.1.txt`: https://github.com/lhmouse/mcfgthread/blob/v2.5-ga.1/licenses/gcc-exception-3.1.txt. The same text as GCC 16.2.0's `COPYING.RUNTIME` but for an https link and a trailing blank line |
| `MCF-Gthread-LICENSE.md` | MCF Gthread `v2.5-ga.1`, `LICENSE.md`: https://github.com/lhmouse/mcfgthread/blob/v2.5-ga.1/LICENSE.md |
| `mingw-w64-runtime.txt` | mingw-w64 `v14.0.0`, `COPYING.MinGW-w64-runtime/COPYING.MinGW-w64-runtime.txt`: https://sourceforge.net/p/mingw-w64/mingw-w64/ci/v14.0.0/tree/COPYING.MinGW-w64-runtime/COPYING.MinGW-w64-runtime.txt |
| `winpthreads.txt` | mingw-w64 `v11.0.0`, `mingw-w64-libraries/winpthreads/COPYING` (the same in v14.0.0): https://sourceforge.net/p/mingw-w64/mingw-w64/ci/v11.0.0/tree/mingw-w64-libraries/winpthreads/COPYING |
| `Mesa-license.html` | Mesa `mesa-11.2.2`, `docs/license.html`: https://gitlab.freedesktop.org/mesa/mesa/-/blob/mesa-11.2.2/docs/license.html |
| `LLVM-LICENSE.txt` | LLVM `llvmorg-3.6.2`, `llvm/LICENSE.TXT`: https://github.com/llvm/llvm-project/blob/llvmorg-3.6.2/llvm/LICENSE.TXT |
| `LLVM-regex-COPYRIGHT.txt` | LLVM `llvmorg-3.6.2`, `llvm/lib/Support/COPYRIGHT.regex`: https://github.com/llvm/llvm-project/blob/llvmorg-3.6.2/llvm/lib/Support/COPYRIGHT.regex |
| `NSIS-COPYING.txt` | NSIS `v312`, `COPYING` of `nsis-3.12-src.tar.bz2` (the same bytes in `nsis-3.12.zip`), its CRLF line ends made LF: https://github.com/nsis-dev/nsis/blob/v312/COPYING |
| `Qt-EntryPoint-BSD-3-Clause.txt` | qtbase `v6.10.3` (source archive SHA-256 `383dc907816338f0cba72088a524c07458dfc69ce684ca9132fcc4fe91c24b0b`, as download.qt.io lists it): the copyright line of `src/entrypoint/qtentrypoint_win.cpp` above the text of `LICENSES/BSD-3-Clause.txt`, https://code.qt.io/cgit/qt/qtbase.git/tree/LICENSES/BSD-3-Clause.txt?h=v6.10.3 |
