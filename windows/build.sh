#!/usr/bin/env bash
# Windows app on this Mac: build.sh lint | test (native) | run | app (cross) | zip | tests (for Wine). See windows/README.md.
set -euo pipefail

# Every Nix package comes from this one nixpkgs; bumping it is in windows/README.md.
nixpkgs=github:NixOS/nixpkgs/478c8314389ef60a6286b825d8ab363ab62f73bd

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out="$root/build/windows"
qt="$out/qt"
app_name=$(sed -n 's/^APP_NAME=//p' "$root/app.env")
version=$(cat "$root/VERSION")
coverage_min=${COVERAGE_MIN:-90}

# Both end up in paths that get removed and rebuilt, so an empty or odd value stops here.
for value in "$app_name" "$version"; do
    [[ $value =~ ^[A-Za-z0-9][A-Za-z0-9._-]*$ ]] || {
        echo "APP_NAME in app.env or VERSION is empty or not a plain name: \"$value\"" >&2
        exit 1
    }
done

if [ -z "${SUBITO_WIN_SHELL:-}" ]; then
    exec env SUBITO_WIN_SHELL=1 nix shell "$nixpkgs#pkgsCross.mingwW64.stdenv.cc" "$nixpkgs#cmake" "$nixpkgs#ninja" \
        "$nixpkgs#_7zz" "$nixpkgs#aqtinstall" "$nixpkgs#clang-tools" --command bash "$0" "$@"
fi

qt_version=6.10.3
mpv_release=20261108
mpv_file=mpv-dev-x86_64-20261108-git-55d3feb45c.7z
mpv_sha256=7c147cb7ceaba717414e782ef4398de728f679db6e86daaa8aeb175670cb7994
mpv="$out/mpv/$mpv_release"
runtime="$qt/mingw1310-runtime"

# --- Qt: aqt checks each archive against the mirror's SHA-256; a stamp marks a finished install ---
aqt_here() { mkdir -p "$out" && (cd "$out" && aqt "$@"); }

qt_mac() {
    [ -f "$qt/.mac-$qt_version" ] && return
    rm -rf "$qt/$qt_version/macos"
    aqt_here install-qt mac desktop "$qt_version" clang_64 --archives qtbase --outputdir "$qt"
    touch "$qt/.mac-$qt_version"
}

qt_windows() {
    if [ ! -f "$qt/.windows-$qt_version" ]; then
        rm -rf "$qt/$qt_version/mingw_64"
        aqt_here install-qt windows desktop "$qt_version" win64_mingw --archives qtbase --outputdir "$qt"
        touch "$qt/.windows-$qt_version"
    fi
    # Qt's software OpenGL, used when the graphics driver has none.
    if [ ! -f "$qt/$qt_version/mingw_64/bin/opengl32sw.dll" ]; then
        aqt_here install-qt windows desktop "$qt_version" win64_mingw --archives opengl32sw --outputdir "$qt"
    fi
    # The MinGW runtime Qt was built with, for the Qt DLLs.
    if [ ! -f "$runtime/libwinpthread-1.dll" ]; then
        aqt_here install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310 --outputdir "$qt/tool"
        mkdir -p "$runtime.tmp"
        cp "$qt/tool/Tools/mingw1310_64/bin/"{libstdc++-6,libgcc_s_seh-1,libwinpthread-1}.dll "$runtime.tmp/"
        rm -rf "$qt/tool" "$runtime"
        mv "$runtime.tmp" "$runtime"
    fi
}

# --- libmpv for Windows: pinned shinchiro build, checked by hash, never run on the Mac ---
mpv_windows() {
    local download="$out/download"
    mkdir -p "$download"
    if ! echo "$mpv_sha256  $download/$mpv_file" | shasum -a 256 -c --status 2>/dev/null; then
        rm -f "$download/$mpv_file"
        # GitHub keeps about 30 days of builds, the SourceForge mirror keeps the weekly ones.
        for url in "https://github.com/shinchiro/mpv-winbuild-cmake/releases/download/$mpv_release/$mpv_file" \
            "https://downloads.sourceforge.net/project/mpv-player-windows/libmpv/$mpv_file"; do
            curl -fL --retry 2 -o "$download/$mpv_file" "$url" && break
        done
        echo "$mpv_sha256  $download/$mpv_file" | shasum -a 256 -c
    fi
    if [ ! -f "$mpv/libmpv-2.dll" ]; then
        rm -rf "$mpv" "$mpv.tmp"
        7zz x -y -bso0 -o"$mpv.tmp" "$download/$mpv_file"
        mv "$mpv.tmp" "$mpv"
    fi
}

# --- win-lint ---
run_lint() {
    find "$here" \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 clang-format --dry-run --Werror
    echo "clang-format: ok"
}

# --- win-test: native build with Xcode's clang, libmpv from Nix, line coverage of windows/core ---
native_build() {
    qt_mac
    local build=$1 mpv_dev mpv_lib
    mpv_dev=$(nix build --no-link --print-out-paths "$nixpkgs#mpv-unwrapped^dev")
    mpv_lib=$(nix build --no-link --print-out-paths "$nixpkgs#mpv-unwrapped^out")
    cmake -G Ninja -S "$here" -B "$build" -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_CXX_COMPILER=/usr/bin/clang++ -DCMAKE_OSX_ARCHITECTURES=arm64 \
        -DCMAKE_PREFIX_PATH="$qt/$qt_version/macos" \
        -DMPV_INCLUDE_DIR="$mpv_dev/include" -DMPV_LIBRARY="$mpv_lib/lib/libmpv.dylib" \
        -DCMAKE_CXX_FLAGS="-fprofile-instr-generate -fcoverage-mapping" \
        -DCMAKE_EXE_LINKER_FLAGS="-fprofile-instr-generate"
    cmake --build "$build"
}

run_test() {
    local build="$out/native"
    native_build "$build"
    # tst_engine plays the sample clips.
    [ -f "$root/build/samples/clips/02_smpte.mp4" ] && [ -f "$root/build/samples/logos/event_loop.mp4" ] ||
        "$root/scripts/make-samples.sh" "$root/build/samples"
    rm -rf "$build/profiles"
    # Offscreen, so a test that starts the GUI by mistake never opens a window on this Mac.
    LLVM_PROFILE_FILE="$build/profiles/%p.profraw" QT_QPA_PLATFORM=offscreen \
        ctest --test-dir "$build" --output-on-failure --no-tests=error
    run_coverage "$build"
}

run_coverage() {
    local build=$1 binary objects=("$build/app/$app_name")
    if [ -z "$(find "$here/core" -name '*.cpp' -print -quit)" ]; then
        echo "coverage: windows/core has no sources yet, ${coverage_min}% gate skipped"
        return
    fi
    while IFS= read -r binary; do
        objects+=(-object "$binary")
    done < <(find "$build/tests" -maxdepth 1 -type f -name 'tst_*')
    xcrun llvm-profdata merge -sparse "$build/profiles/"*.profraw -o "$build/coverage.profdata"
    xcrun llvm-cov export -summary-only -instr-profile "$build/coverage.profdata" "${objects[@]}" \
        >"$build/coverage.json"
    python3 - "$coverage_min" "$build/coverage.json" "$here/core/" <<'EOF'
import json, sys
minimum, report, core = float(sys.argv[1]), sys.argv[2], sys.argv[3]
total = covered = 0
for file in json.load(open(report))["data"][0]["files"]:
    if file["filename"].startswith(core):
        total += file["summary"]["lines"]["count"]
        covered += file["summary"]["lines"]["covered"]
if total == 0:
    sys.exit("coverage: windows/core has sources but no lines in the report")
pct = 100.0 * covered / total
if pct < minimum:
    sys.exit("coverage: windows/core line coverage %.1f%% is below the %g%% gate" % (pct, minimum))
print("windows/core line coverage: %.1f%% (gate %g%%)" % (pct, minimum))
EOF
}

# --- win-run: the native build on this Mac's screen, for walking rehearsal-test.md by hand (main thread only) ---
run_native() {
    local build="$out/native"
    native_build "$build"
    # Its coverage counters go where win-test clears them, never into the working folder.
    LLVM_PROFILE_FILE="$build/profiles/run-%p.profraw" exec "$build/app/$app_name" ${SHOW:+"$SHOW"}
}

# --- win-app: cross build with Nix's mingw-w64 gcc into the portable folder ---
cross_configure() {
    local build=$1 testing=$2 mcf
    qt_mac
    qt_windows
    mpv_windows
    mcf=$(nix build --no-link --print-out-paths "$nixpkgs#pkgsCross.mingwW64.windows.mcfgthreads^*")
    MCFGTHREAD_DEV=$(grep -e '-dev$' <<<"$mcf")
    MCFGTHREAD=$(grep -v -e '-dev$' <<<"$mcf")
    export MCFGTHREAD_DEV MCFGTHREAD
    cmake -G Ninja -S "$here" -B "$build" \
        -DCMAKE_TOOLCHAIN_FILE="$here/mingw-w64.cmake" -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING="$testing" \
        -DCMAKE_PREFIX_PATH="$qt/$qt_version/mingw_64" -DCMAKE_FIND_ROOT_PATH="$qt/$qt_version/mingw_64" \
        -DQT_HOST_PATH="$qt/$qt_version/macos" \
        -DMPV_INCLUDE_DIR="$mpv/include" -DMPV_LIBRARY="$mpv/libmpv.dll.a"
}

build_app() {
    local build="$out/cross" dest="$out/$app_name"
    cross_configure "$build" OFF
    cmake --build "$build"

    rm -rf "$dest"
    mkdir -p "$dest/platforms" "$dest/imageformats"
    cp "$build/app/$app_name.exe" "$mpv/libmpv-2.dll" "$runtime/"*.dll "$dest/"
    cp "$qt/$qt_version/mingw_64/bin/"{Qt6Core,Qt6Gui,Qt6Widgets,Qt6OpenGL,Qt6OpenGLWidgets,opengl32sw}.dll "$dest/"
    cp "$qt/$qt_version/mingw_64/plugins/platforms/qwindows.dll" "$dest/platforms/"
    cp "$qt/$qt_version/mingw_64/plugins/imageformats/"*.dll "$dest/imageformats/"
    # The --mcp show_file_format tool serves this copy.
    cp "$root/docs/show-files.md" "$dest/"
    check_imports "$dest"
    echo "folder: $dest ($(du -sh "$dest" | cut -f1))"
}

# --- win-wine: the core's QtTest programs, cross-built into a folder of their own for wine.sh ---
build_tests() {
    local build="$out/cross-tests" dest="$out/tests"
    cross_configure "$build" ON
    cmake --build "$build" --target tst_vectors tst_paths tst_core
    rm -rf "$dest"
    mkdir -p "$dest"
    cp "$build/tests/"tst_{vectors,paths,core}.exe "$runtime/"*.dll "$qt/$qt_version/mingw_64/bin/"Qt6{Core,Test}.dll "$dest/"
    check_imports "$dest"
}

# Every DLL any binary imports is in the folder or ships with Windows (vulkan-1.dll comes with the GPU driver).
check_imports() {
    local dest=$1 imports dll missing=0
    local windows_dlls="advapi32 authz avicap32 avrt bcrypt bcryptprimitives comdlg32 crypt32 d2d1 d3d11 d3d9 dwmapi
dwrite dxgi gdi32 imagehlp imm32 iphlpapi kernel32 mpr msvcrt netapi32 normaliz ntdll ole32 oleaut32 opengl32 secur32
setupapi shcore shell32 shlwapi user32 userenv uxtheme version vulkan-1 winmm wldap32 ws2_32 wtsapi32"
    imports=$(find "$dest" \( -name '*.exe' -o -name '*.dll' \) -exec x86_64-w64-mingw32-objdump -p {} \; |
        sed -n 's/^[[:space:]]*DLL Name: //p' | sort -uf)
    for dll in $imports; do
        [ -f "$dest/$dll" ] && continue
        [[ $dll == api-ms-win-* ]] && continue
        grep -qixF "${dll%.*}" <<<"${windows_dlls//[[:space:]]/$'\n'}" && continue
        echo "missing DLL: $dll" >&2
        missing=1
    done
    [ "$missing" = 0 ] || exit 1
    echo "imports ok: $(tr '\n' ' ' <<<"$imports")"
}

# --- win-zip ---
make_zip() {
    build_app
    local zip="$root/build/$app_name-$version-windows-x64.zip"
    rm -f "$zip"
    (cd "$out" && zip -qr -X "$zip" "$app_name")
    echo "zip: $zip ($(du -h "$zip" | cut -f1))"
}

case "${1:-}" in
lint) run_lint ;;
test) run_test ;;
run) run_native ;;
app) build_app ;;
zip) make_zip ;;
tests) build_tests ;;
*)
    echo "usage: $0 lint | test | run | app | zip | tests" >&2
    exit 64
    ;;
esac
