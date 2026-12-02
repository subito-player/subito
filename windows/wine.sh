#!/usr/bin/env bash
# make win-wine: runs the cross-built exe under Wine (x86_64 through Rosetta). See windows/README.md, "Wine".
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
# The only skip: this Wine is x86_64 and needs Rosetta. Any other failure fails the target.
arch -x86_64 /usr/bin/true 2>/dev/null || {
    echo "skipped: Rosetta is not installed, so x86_64 Wine cannot run (softwareupdate --install-rosetta)"
    exit 0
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
