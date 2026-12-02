#!/usr/bin/env bash
# make win-wine: runs the cross-built exe and the core's QtTest programs under Wine (x86_64 through Rosetta).
# See windows/README.md, "Wine".
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/.." && pwd)
out="$root/build/windows"
app_name=$(sed -n 's/^APP_NAME=//p' "$root/app.env")
version=$(cat "$root/VERSION")
exe="$out/$app_name/$app_name.exe"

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

# Private prefix; no Mono, Gecko or display driver, so nothing opens on the Mac's screen. Wine errors stay on.
export WINEPREFIX="$prefix" WINEDEBUG=fixme-all MVK_CONFIG_LOG_LEVEL=0 WINEDLLOVERRIDES="mscoree,mshtml,winemac.drv="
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
