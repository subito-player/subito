#!/usr/bin/env bash
# make win-wine: the cross-built exe, the core's QtTest programs and the installer under Wine (x86_64 through Rosetta).
# See windows/README.md, "Wine".
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out="$root/build/windows"
app_name=$(sed -n 's/^APP_NAME=//p' "$root/app.env")
bundle_id=$(sed -n 's/^BUNDLE_ID=//p' "$root/app.env")
update_repo=$(sed -n 's/^UPDATE_REPO=//p' "$root/app.env")
version=$(cat "$root/VERSION")
exe="$out/$app_name/$app_name.exe"
setup="$root/build/$app_name-$version-windows-x64-setup.exe"

wine_version=11.21
wine_file=wine-devel-$wine_version-macos-x64.tar.xz
wine_sha256=9909b486657e10ab66c7279371ae1f990345b596b3b1b3a0cf21f28af24fa0ce
wine_dir="$out/wine/$wine_version"
wine_bin="$wine_dir/Wine Devel.app/Contents/Resources/wine/bin/wine"
wineserver="$wine_dir/Wine Devel.app/Contents/Resources/wine/bin/wineserver"
prefix="$out/wineprefix"

[ -f "$exe" ] || {
    echo "no $exe: run make win-app first" >&2
    exit 1
}
[ -f "$setup" ] || {
    echo "no $setup: run make win-setup first" >&2
    exit 1
}
[ -f "$out/tests/tst_vectors.exe" ] || {
    echo "no $out/tests: run windows/build.sh tests first" >&2
    exit 1
}
# The only skip: this Wine is x86_64 and needs Rosetta. Any other failure, the probe's included, fails the target.
[ -f /Library/Apple/usr/libexec/oah/libRosettaRuntime ] || {
    echo "skipped: Rosetta is not installed, so x86_64 Wine cannot run (softwareupdate --install-rosetta)"
    exit 0
}
arch -x86_64 /usr/bin/true || {
    echo "Rosetta is installed but cannot run x86_64 code (arch -x86_64 /usr/bin/true failed)" >&2
    exit 1
}

# --- Wine: Gcenx build, checked by hash, unpacked under build/ only ---
mkdir -p "$out/wine"
if ! echo "$wine_sha256  $out/wine/$wine_file" | shasum -a 256 -c --status 2>/dev/null; then
    rm -f "$out/wine/$wine_file"
    curl -fL --retry 2 -o "$out/wine/$wine_file" \
        "https://github.com/Gcenx/macOS_Wine_builds/releases/download/$wine_version/$wine_file"
    echo "$wine_sha256  $out/wine/$wine_file" | shasum -a 256 -c
fi
if [ ! -x "$wine_bin" ]; then
    rm -rf "$wine_dir" "$wine_dir.tmp"
    mkdir -p "$wine_dir.tmp"
    tar -xJf "$out/wine/$wine_file" -C "$wine_dir.tmp"
    mv "$wine_dir.tmp" "$wine_dir"
fi

# Private prefix; no Mono, Gecko or display driver, so nothing opens on the Mac's screen, and no menu builder, so a
# shortcut makes no Mac launcher. Wine errors stay on.
export WINEPREFIX="$prefix" WINEDEBUG=fixme-all MVK_CONFIG_LOG_LEVEL=0
export WINEDLLOVERRIDES="mscoree,mshtml,winemac.drv=;winemenubuilder.exe=d"
wine() { arch -x86_64 "$wine_bin" "$@"; }
log="$out/wine.log"

# Stops this prefix's wineserver and its processes only, never another Wine on the Mac.
stop_wineserver() {
    WINEPREFIX="$prefix" arch -x86_64 "$wineserver" -k 2>/dev/null || true
    WINEPREFIX="$prefix" arch -x86_64 "$wineserver" -w 2>/dev/null || true
}
trap stop_wineserver EXIT

status=0
line=$(wine "$exe" --version 2>"$log" | tr -d '\r') || status=$?
if [ "$status" != 0 ]; then
    echo "$exe --version failed under Wine (exit $status), last lines of $log:" >&2
    tail -n 20 "$log" >&2
    exit 1
fi
echo "$line"
[ "$line" = "$app_name $version" ] || {
    echo "expected \"$app_name $version\" from $exe under Wine, log: $log" >&2
    exit 1
}

# --- The core's QtTest programs, files through Wine's Z: drive ---
# QtTest logs stdout to the debugger when the process has no console window, as here; a file it writes always.
windows_path() { printf 'Z:%s' "${1//\//\\}"; }
SUBITO_VECTORS=$(windows_path "$root/Tests/vectors")
# tst_vectors replays mcp.json through this exe's --mcp.
SUBITO_EXE=$(windows_path "$exe")
export SUBITO_VECTORS SUBITO_EXE
for test in tst_vectors tst_paths tst_core; do
    report="$out/$test-wine.txt"
    status=0
    rm -f "$report"
    wine "$out/tests/$test.exe" -o "$(windows_path "$report"),txt" >/dev/null 2>"$out/$test-wine.log" || status=$?
    tr -d '\r' 2>/dev/null <"$report" | grep -E '^(QINFO|FAIL|SKIP|Totals)' || true
    # QtTest counts initTestCase and cleanupTestCase as passes, so a run of no test reads "2 passed"; a skip fails too.
    passed=$(tr -d '\r' 2>/dev/null <"$report" |
        sed -n 's/^Totals: \([0-9]*\) passed, 0 failed, 0 skipped,.*/\1/p') || passed=
    [ "$status" = 0 ] && [ "${passed:-0}" -gt 2 ] || {
        echo "$test.exe failed under Wine (exit $status, ${passed:-no} passed, none failed or skipped): $report" >&2
        echo "Wine log: $out/$test-wine.log" >&2
        exit 1
    }
done

# --- --check of the samples: exit code and finding kinds per cue as the Mac app's (windows/tests/samples-check.json) ---
samples="$root/build/samples/samples.concert.json"
[ -f "$samples" ] || "$root/scripts/make-samples.sh" "$root/build/samples"
status=0
wine "$exe" --check "$(windows_path "$samples")" >"$out/check-wine.json" 2>"$out/check-wine.log" || status=$?
python3 - "$out/check-wine.json" "$status" "$here/tests/samples-check.json" <<'EOF'
import json, sys
report, code, mac = json.load(open(sys.argv[1])), int(sys.argv[2]), json.load(open(sys.argv[3]))
got = {"exitCode": code, "cueKinds": [[f["cue"], f["kind"]] for f in report["findings"] if f["cue"] is not None]}
print("--check under Wine:", json.dumps(got))
sys.exit(0 if got == mac else "--check under Wine differs from the Mac app's: " + json.dumps(mac))
EOF

# --- The installer: silent install, upgrade and uninstall into a folder of the prefix; settings and logs stay ---
key="HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\\$bundle_id"
install="C:\\subito-setup-test\\$app_name"
installed="$prefix/drive_c/subito-setup-test/$app_name"
profile="$prefix/drive_c/users/$(id -un)"
start_menu="$profile/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/$app_name.lnk"
desktop="$profile/Desktop"
kept=("$profile/AppData/Roaming/$app_name/setup-test.txt" "$profile/AppData/Local/$app_name/Logs/setup-test.log")
setup_log="$out/setup-wine.log"
: >"$setup_log"
setup_failed() {
    echo "installer under Wine: $*; Wine log: $setup_log" >&2
    exit 1
}
[ -d "$profile" ] || setup_failed "no user folder $profile in the prefix"
# Wine links Desktop to the Mac's own; a folder of the prefix keeps the installer's shortcut inside it.
if [ -L "$desktop" ]; then
    rm "$desktop"
    mkdir "$desktop"
fi
# What a run stopped halfway may have left.
rm -rf "${installed%/*}" "$start_menu" "$desktop/$app_name.lnk"
wine reg delete "$key" /f >/dev/null 2>&1 || true
for file in "${kept[@]}"; do
    mkdir -p "${file%/*}"
    echo kept >"$file"
done

install_silently() {
    local status=0
    wine "$setup" /S "/D=$install" >>"$setup_log" 2>&1 || status=$?
    [ "$status" = 0 ] || setup_failed "the silent install exited $status"
    line=$(wine "$install\\$app_name.exe" --version 2>>"$setup_log" | tr -d '\r') || true
    [ "$line" = "$app_name $version" ] || setup_failed "the installed exe printed \"$line\", not \"$app_name $version\""
}

install_silently
values=$(wine reg query "$key" 2>>"$setup_log" | tr -d '\r' | sed -n 's/^    //p') || true
expected="DisplayName    REG_SZ    $app_name
DisplayVersion    REG_SZ    $version
DisplayIcon    REG_SZ    $install\\$app_name.exe
InstallLocation    REG_SZ    $install
UninstallString    REG_SZ    \"$install\\Uninstall.exe\"
QuietUninstallString    REG_SZ    \"$install\\Uninstall.exe\" /S
URLInfoAbout    REG_SZ    https://github.com/$update_repo
NoModify    REG_DWORD    0x1
NoRepair    REG_DWORD    0x1"
[ "$(grep -v '^EstimatedSize ' <<<"$values" | LC_ALL=C sort)" = "$(LC_ALL=C sort <<<"$expected")" ] ||
    setup_failed "the uninstall key $key holds
$values
not
$expected"
# In KB, as Apps & features reads it: the folder's bytes / 1024, give or take the sizes NSIS rounds up.
size=$(sed -n 's/^EstimatedSize    REG_DWORD    0x\([0-9a-f]*\)$/\1/p' <<<"$values")
folder_kb=$(python3 -c 'import os, sys; print(sum(os.path.getsize(os.path.join(d, f))
    for d, _, files in os.walk(sys.argv[1]) for f in files) // 1024)' "$out/$app_name")
[ -n "$size" ] && [ $((16#$size)) -ge "$folder_kb" ] && [ $((16#$size)) -le $((folder_kb + 100)) ] ||
    setup_failed "EstimatedSize is ${size:-missing} (hex), the folder is $folder_kb KB"
[ -f "$start_menu" ] && [ -f "$desktop/$app_name.lnk" ] || setup_failed "no Start menu or desktop shortcut"
echo "installer: $line in $install, uninstall key and shortcuts ok"

# An upgrade deletes what the old install listed, a DLL a newer version dropped, and never a file it did not install.
echo 'dropped.dll' >>"$installed/installed-files.txt"
echo old >"$installed/dropped.dll"
echo mine >"$installed/mine.txt"
install_silently
[ ! -e "$installed/dropped.dll" ] || setup_failed "the upgrade left dropped.dll, which the old install listed"
[ -f "$installed/mine.txt" ] || setup_failed "the upgrade deleted mine.txt, which no install listed"
rm "$installed/mine.txt"
echo "installer: upgrade over it ok"

status=0
wine "$install\\Uninstall.exe" /S >>"$setup_log" 2>&1 || status=$?
[ "$status" = 0 ] || setup_failed "the silent uninstall exited $status"
# The uninstaller goes on from a copy in %TEMP% and returns at once: wait for every process of the prefix.
arch -x86_64 "$wineserver" -w
[ ! -e "$installed" ] || setup_failed "the uninstall left $installed: $(ls -A "$installed" | tr '\n' ' ')"
! wine reg query "$key" >/dev/null 2>&1 || setup_failed "the uninstall left the key $key"
[ ! -e "$start_menu" ] && [ ! -e "$desktop/$app_name.lnk" ] || setup_failed "the uninstall left a shortcut"
for file in "${kept[@]}"; do
    [ "$(cat "$file" 2>/dev/null)" = kept ] || setup_failed "the uninstall touched $file"
    rm "$file"
done
rmdir "${installed%/*}"
echo "installer: uninstall ok, settings and logs kept"
