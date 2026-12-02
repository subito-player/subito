#!/usr/bin/env bash
# GPL source of libmpv-2.dll (shinchiro 20261108): release-sources.sh [--list] [--no-toolchain] [--only REGEX] [--copyleft] [OUTDIR]
set -euo pipefail

root=$(cd "$(dirname "$0")/.." && pwd)
out=build/release/sources
list=0
toolchain=1
copyleft=0
only=
while [ $# -gt 0 ]; do
    case $1 in
    --list) list=1 ;;
    --no-toolchain) toolchain=0 ;;
    --copyleft) copyleft=1 ;;
    --only)
        only=${2:?--only needs a regex}
        shift
        ;;
    -h | --help)
        echo "usage: $0 [--list] [--no-toolchain] [--only REGEX] [--copyleft] [OUTDIR]"
        exit 0
        ;;
    -*)
        echo "unknown option: $1" >&2
        exit 64
        ;;
    *) out=$1 ;;
    esac
    shift
done

hash_of() {
    local algo=$1 file=$2
    if command -v "${algo}sum" >/dev/null 2>&1; then
        "${algo}sum" "$file" | cut -d' ' -f1
    else
        shasum -a "${algo#sha}" "$file" | cut -d' ' -f1
    fi
}

url_of() {
    local src=$1 rev=$2
    case $src in
    gh:*) echo "https://github.com/${src#gh:}/archive/$rev.tar.gz" ;;
    cb:*) echo "https://codeberg.org/${src#cb:}/archive/$rev.tar.gz" ;;
    gs:*) echo "https://${src#gs:}/+archive/$rev.tar.gz" ;;
    gl:*) echo "https://${src#gl:}/-/archive/$rev/$(basename "${src#gl:}")-$rev.tar.gz" ;;
    *) echo "$src" ;;
    esac
}

ext_of() {
    case $1 in
    *.tar.xz) echo tar.xz ;;
    *.crate) echo crate ;;
    *) echo tar.gz ;;
    esac
}

fetch() {
    local file=$1 url=$2 check=$3 got
    if [ ! -s "$file" ]; then
        curl -fsSL --retry 3 -o "$file.part" "$url"
        mv "$file.part" "$file"
    fi
    if [ -n "$check" ]; then
        got=$(hash_of "${check%%:*}" "$file")
        if [ "$got" != "${check#*:}" ]; then
            rm -f "$file"
            echo "checksum mismatch: $file" >&2
            return 1
        fi
    fi
}

table() {
    cat <<'TABLE'
lib|ffmpeg|GPL-3.0-or-later|1ddef7d76d8112358885243bde6b9e7c11e8dcaa|gh:FFmpeg/FFmpeg|
lib|mpv|GPL-2.0-or-later|55d3feb45c3dda1afd02b3087d3463c57d6514f7|gh:mpv-player/mpv|
lib|aom|BSD-2-Clause|b2347b8175a5b7d62cf9189fc298475a0d0d495b|gs:aomedia.googlesource.com/aom|
lib|bzip2|bzip2-1.0.6|66c46b8c9436613fd81bc5d03f63a61933a4dcc3|gl:gitlab.com/bzip2/bzip2|
lib|lame|LGPL-2.0-or-later|9a5b35c430a2e6d150d65a96c7d7acdd64962a8f|gl:gitlab.com/shinchiro/lame|
lib|lcms2|MIT|689a84bcae6dc0173f3f45b55ffb8dea721c3d6b|gh:mm2/Little-CMS|
lib|openssl|Apache-2.0|d8bf6cdd4849925c30e4f1911c7acb49cb34b702|gh:openssl/openssl|
lib|libssh|LGPL-2.1-or-later|904cbd21a53928f8f687092c77de59f45410dcce|gl:gitlab.com/libssh/libssh-mirror|
lib|libsrt|MPL-2.0|5c8272843d9d098a5049cbafdb7b513a8eb4bb24|gh:Haivision/srt|
lib|libass|ISC|fada3a6901319b2ba36ff40ec25c805c2bac0e60|gh:libass/libass|
lib|libbluray|LGPL-2.1-or-later|f33a738fd7bb8b5e1148b0a5424778db7342450b|gl:code.videolan.org/videolan/libbluray|
lib|libdvdnav|GPL-2.0-or-later|8147ccd35e5aae4afdd21171cf7b6b4d8f179d28|gl:code.videolan.org/videolan/libdvdnav|
lib|libdvdread|GPL-2.0-or-later|0f30df53125b564ef45903714403ce0a1e6c5e9e|gl:code.videolan.org/videolan/libdvdread|
lib|libdvdcss|GPL-2.0-or-later|811ce97a1d4d1c9d936f4b2707f533a9ef768251|gl:code.videolan.org/videolan/libdvdcss|
lib|libmodplug|public-domain|6b3937da975eff2627fa8f73fa093b7769c1bff5|gh:Konstanty/libmodplug|
lib|libpng|libpng-2.0|a70313dbb68987be6834879f449d527687ec659a|gh:glennrp/libpng|
lib|libsoxr|LGPL-2.1-or-later|945b592b70470e29f917f4de89b4281fbbd540c0|gl:gitlab.com/shinchiro/soxr|
lib|libbs2b|MIT|5ca2d59888df047f1e4b028e3a2fd5be8b5a7277|gh:alexmarsev/libbs2b|
lib|libvpx|BSD-3-Clause|2a406e82885f1560e52fac4e484553526fe2c60e|gs:chromium.googlesource.com/webm/libvpx|
lib|libwebp|BSD-3-Clause|646eb38008299ea2115d5eec6fdd7abf55f19502|gs:chromium.googlesource.com/webm/libwebp|
lib|libzimg|WTFPL|67e0603271c080e22c8429856dd4a8a56587e61e|gh:sekrit-twc/zimg|
lib|graphengine|WTFPL|91c6af4c795c5396d8b974f24b4d2e2ecca04e2d|gh:sekrit-twc/graphengine|
lib|libmysofa|BSD-3-Clause|648eed03472e6720a1ea45d1a1f86c4efb569ff9|gh:hoene/libmysofa|
lib|fontconfig|HPND-sell-variant|cbf1db7f1bd01e641968ca0818e05b0819ce6c74|gl:gitlab.freedesktop.org/fontconfig/fontconfig|
lib|harfbuzz|MIT|9644ff2a0f4ec0e0185438b052e28866e18cf761|gh:harfbuzz/harfbuzz|
lib|opus|BSD-3-Clause|0145a6248c2171bb6c4e03fb54fe016b5123e37e|gh:xiph/opus|
lib|speex|BSD-3-Clause|09b569d1b437e5edccf3406a38714ad795e46d38|gh:xiph/speex|
lib|vorbis|BSD-3-Clause|1b75110b5a2754ba1931d82dd83cb822b266a21d|gh:xiph/vorbis|
lib|ogg|BSD-3-Clause|06a5e0262cdc28aa4ae6797627a783b5010440f0|gh:xiph/ogg|
lib|x264|GPL-2.0-or-later|0480cb05fa188d37ae87e8f4fd8f1aea3711f7ee|gl:code.videolan.org/videolan/x264|
lib|x265|GPL-2.0-or-later|1836f70c17cde142ac023da71a96ba9cc49c9213|gh:Multicorewareinc/x265|
lib|libxml2|MIT|febeb5c91fffeca92b84162d57a1832fe5a60b09|gh:GNOME/libxml2|
lib|libvpl|MIT|412c5cffe3022d5ebb8a955c3b30afe7bd2e3929|gh:intel/libvpl|
lib|libjxl|BSD-3-Clause|1e812edf683fa48b540c193aba0a4b69ad44827f|gh:libjxl/libjxl|
lib|highway|Apache-2.0 OR BSD-3-Clause|1b2eb456bc50da9d02d7514803da1d43024fd4d5|gh:google/highway|
lib|brotli|MIT|d89c4b1c52e25ddafe047bc78bbee5c1e24b1809|gh:google/brotli|
lib|libplacebo|LGPL-2.1-or-later|9fabf6d5057c40089afb020017c6347002b07308|gh:haasn/libplacebo|
lib|glad|MIT|0a7cf1af9e25e02821587bd4095807fc90b6426a|gh:Dav1dde/glad|
lib|fast_float|Apache-2.0 OR MIT OR BSL-1.0|dbeabeeb3e6791cb96994c2a7a084c36e62ccfb2|gh:fastfloat/fast_float|
lib|xxhash|BSD-2-Clause|2ec67caeb18ec15ae60c0853174331089acddfc0|gh:Cyan4973/xxHash|
lib|libzvbi|GPL-2.0-or-later|34bb6f660c5c1bacd4a66cc7b22311e4ca3c1ab5|gh:zapping-vbi/zvbi|
lib|libaribcaption|MIT|b430979589ad1b6cd3c7a00cbefad31591cce3aa|gh:xqq/libaribcaption|
lib|svtav1|BSD-3-Clause-Clear|e3d63405f9ba8219913a7276c2c47d10e5d022fe|gl:gitlab.com/AOMediaCodec/SVT-AV1|
lib|dav1d|BSD-2-Clause|e5af12796d46cd7788e5f5349da1a27c5f7a8f1a|gl:code.videolan.org/videolan/dav1d|
lib|vapoursynth|LGPL-2.1-or-later|e46204429041e95a881b61eedddd46c08f9a307c|gh:vapoursynth/vapoursynth|
lib|uavs3d|BSD-3-Clause|0e20d2c291853f196c68922a264bcd8471d75b68|gh:uavs3/uavs3d|
lib|davs2|GPL-2.0-or-later|f50435051b72c168c2b566c544e27fcff71ba61a|gh:saindriches/davs2|
lib|rubberband|GPL-2.0-or-later|e4296ac80b1170018a110bc326fd0d45a0eb27d6|gh:breakfastquay/rubberband|
lib|libsamplerate|BSD-2-Clause|0844c208f683527c08ea8a80acc13b398aa9c8bf|gh:libsndfile/libsamplerate|
lib|libva|MIT|f052e984e0c8bf10784198cc311b23c567b1367f|gh:intel/libva|
lib|openal-soft|LGPL-2.0-or-later|2fc99332b9be52a62c8d7525ce444c70c48e530a|gh:kcat/openal-soft|
lib|libsdl2|Zlib|cee83f2d9a916e9de30c5712e798541fdc134b06|gh:libsdl-org/SDL|
lib|amf-headers|MIT|57ee0cfb0e1a08d9041f77435653794c1b012be0|gh:GPUOpen-LibrariesAndSDKs/AMF|
lib|avisynth-headers|GPL-2.0-or-later WITH AviSynth-exception|21fdc997f9724b994896ba5520ddf64d677976b3|gh:AviSynth/AviSynthPlus|
lib|nvcodec-headers|MIT|f2053071ea93137255b6dcf42e9b4c9e0965a44e|gh:FFmpeg/nv-codec-headers|
lib|fribidi|LGPL-2.1-or-later|15393e4937aa95bcf865d92143735746aeb654fa|gh:fribidi/fribidi|
lib|libjpeg|BSD-3-Clause AND IJG AND Zlib|29e4d9b0178f08158fc72c6068f086c5ba27b772|gh:libjpeg-turbo/libjpeg-turbo|
lib|libarchive|BSD-2-Clause|eb57ffefe20e98eb7ba05829ee1c23b90e589a71|gh:libarchive/libarchive|
lib|xz|0BSD|3d078b52adbff566ccfc51067dfbf742ecf3ef86|gh:tukaani-project/xz|
lib|zlib|Zlib|b342eef204dc5c15cbe5bbf020d3a4ada26724ca|gh:zlib-ng/zlib-ng|
lib|zstd|BSD-3-Clause OR GPL-2.0-only|5633b0e20f89d53d1f81d725f5dea2457d961e5e|gh:facebook/zstd|
lib|luajit|MIT|a9381a0912c2423a51fb1986d2d6f19ca9e8daed|gh:openresty/luajit2|
lib|uchardet|MPL-1.1 OR GPL-2.0-or-later OR LGPL-2.1-or-later|06029ec3340cdf6bf9a6a537dafb3f39eda0560e|gl:gitlab.freedesktop.org/uchardet/uchardet|
lib|mujs|ISC|01a75ff4324ae8a54cae91a26edd38029424edaa|cb:ccxvii/mujs|
lib|vulkan-header|Apache-2.0 OR MIT|88487f687f3100ebe1d3559a8a34d971ee85b977|gh:KhronosGroup/Vulkan-Headers|
lib|vulkan|Apache-2.0|f61c41f6b4c0a2fa3d2b900ab690febbf3235172|gh:KhronosGroup/Vulkan-Loader|
lib|shaderc|Apache-2.0|4f0683ab2419ecbb9e18c9edfd4ffd70c2ba8cc6|gh:google/shaderc|
lib|glslang|BSD-3-Clause AND Apache-2.0 AND MIT|83f75db6ada23801a65eed1cde4763a0a5bfbda6|gh:KhronosGroup/glslang|
lib|spirv-tools|Apache-2.0|b570f00a782a7bf4006964e8284dd8c10c4c549b|gh:KhronosGroup/SPIRV-Tools|
lib|spirv-headers|MIT|6efe5ae6b7c6ad29da3f2cc3f164b9c3d72b78b1|gh:KhronosGroup/SPIRV-Headers|
lib|spirv-cross|Apache-2.0|57e4efcc84112abcd426dc5ec248b5339bee04f2|gh:KhronosGroup/SPIRV-Cross|
lib|subrandr|MIT|a41311bb5e382abcc47ef141e2ea1098d22a8d58|gh:afishhh/subrandr|
lib|libsixel|MIT|af12e5bc6f3f69ad83479da85ddb371420da9b17|gh:saitoha/libsixel|
lib|curl|curl|24ff74fa8db2dd84b2acd190a1bcc04b7d69e1e7|gh:curl/curl|
lib|c-ares|MIT|46266f4ae2d309ce52009d85fc6198b5f0db6225|gh:c-ares/c-ares|
lib|libpsl|MIT|aa3a80e18f25caf3916636c8668dcc0fff7c016d|gh:rockdaboot/libpsl|
lib|nghttp2|MIT|3b06511afdf55076272994eb8c9d77acf75e5225|gh:nghttp2/nghttp2|
lib|nghttp3|MIT|e37dc6bbc6085f973087278d764c4f7dd51c6323|gh:ngtcp2/nghttp3|
lib|ngtcp2|MIT|e82176c8105490eeedb1ee1c805578d9ea867672|gh:ngtcp2/ngtcp2|
lib|libudfread|LGPL-2.1-or-later|b0bc6957e7e07d5f35391f210596d9eb71cffdd9|gl:code.videolan.org/videolan/libudfread|
lib|libunibreak|Zlib|32555542453f59101356ecbb8686f5e198f92b62|gh:adah1972/libunibreak|
lib|freetype2|FTL OR GPL-2.0-or-later|c4a3c188e82bc5b457390a87630ac782316421a1|gh:freetype/freetype|
lib|angle-headers|BSD-3-Clause|97d96dab705cf5b856885d42d736e2cd1881a63e|gh:google/angle|
recipe|mpv-winbuild-cmake|GPL-2.0-only|bda10a2816ce9908d419b3f4b564227330457e76|gh:shinchiro/mpv-winbuild-cmake|
sub|libpsl-list|MPL-2.0|e1b8015c3b2f0f4f8c18659c2480fc1a22c07b20|gh:publicsuffix/list|
sub|nghttp3-sfparse|MIT|4b313cfd2e1b389ae632b36dcd50402307289af2|gh:ngtcp2/sfparse|
tar|libopenmpt|BSD-3-Clause|0.7.12|https://lib.openmpt.org/files/libopenmpt/src/libopenmpt-0.7.12+release.autotools.tar.gz|sha256:79ab3ce3672601e525b5cc944f026c80c03032f37d39caa84c8ca3fdd75e0c98
tar|lzo|GPL-2.0-or-later|2.10|https://www.oberhumer.com/opensource/lzo/download/lzo-2.10.tar.gz|sha1:4924676a9bae5db58ef129dc1cebce3baa3c4b5d
tar|libiconv|LGPL-2.1-or-later|1.18|https://ftp.gnu.org/pub/gnu/libiconv/libiconv-1.18.tar.gz|sha256:3b08f5f4f9b4eb82f151a7040bfd6fe6c6fb922efe4b1659c66ea933276965e8
tar|opus-dnn|BSD-3-Clause|8a07d57c4fce|https://media.xiph.org/opus/models/opus_data-8a07d57c4fce6fb30f23b3e0d264004e04f1d7b421f5392ef61543d021a439af.tar.gz|sha256:8a07d57c4fce6fb30f23b3e0d264004e04f1d7b421f5392ef61543d021a439af
toolchain|llvm-project|Apache-2.0 WITH LLVM-exception|ca7933e47d3a3451d81e72ac174dcb5aa28b59d1|gh:llvm/llvm-project|
toolchain|mingw-w64|ZPL-2.1 AND public-domain|5ea8e9facd013b815f5f29f20ef26a566319a3de|gh:mingw-w64/mingw-w64|
toolchain|cppwinrt|MIT|d6cff316a991152071038668fb586a8b5ab1d51f|gh:microsoft/cppwinrt|
toolchain|rust-std-src|MIT OR Apache-2.0|1ed2df61a19042f231709eb05d032ae9e2cb2084|https://static.rust-lang.org/dist/2026-08-05/rust-src-nightly.tar.xz|sha256:b03bfe0cc73b77d00e57cdfe895fa1bbcb0b6cfad236eaae4294ebe55aca6526
TABLE
}

crates() {
    local rev
    rev=$(table | awk -F'|' '$2 == "subrandr" { print $4 }')
    curl -fsSL "https://raw.githubusercontent.com/afishhh/subrandr/$rev/Cargo.lock" | awk '
        /^name = / { gsub(/"/, "", $3); name = $3 }
        /^version = / { gsub(/"/, "", $3); version = $3 }
        /^checksum = / {
            gsub(/"/, "", $3)
            printf "crate|%s|per-crate|%s|https://static.crates.io/crates/%s/%s-%s.crate|sha256:%s\n", name, version, name, name, version, $3
        }'
}

rows() {
    table | awk -F'|' -v tc="$toolchain" 'tc == 1 || $1 != "toolchain"'
    crates
}

tmp=$(mktemp)
trap 'rm -f "$tmp"' EXIT
rows | awk -F'|' -v re="$only" 're == "" || $2 ~ re' >"$tmp"

if [ "$list" = 1 ]; then
    while IFS='|' read -r group name licence rev src check; do
        printf '%s\t%s\t%s\n' "$name" "$rev" "$(url_of "$src" "$rev")"
    done <"$tmp"
    exit 0
fi

mkdir -p "$out/crates"
manifest="$out/SOURCES.tsv"
: >"$manifest"
while IFS='|' read -r group name licence rev src check; do
    url=$(url_of "$src" "$rev")
    file="$out/$name-$(printf '%.12s' "$rev").$(ext_of "$url")"
    if [ "$group" = crate ]; then
        file="$out/crates/$name-$rev.crate"
    fi
    echo "fetch $name $rev"
    fetch "$file" "$url" "$check"
    if [ "$group" = crate ]; then
        licence=$(tar -xzOf "$file" "$name-$rev/Cargo.toml" | awk -F'"' '/^license = "/ && !found { print $2; found = 1 }')
        if [ -z "$licence" ]; then
            echo "crate $name $rev: its Cargo.toml has no license field" >&2
            exit 1
        fi
    fi
    printf '%s\t%s\t%s\t%s\t%s\n' "$name" "$licence" "$rev" "$url" "${file#"$out"/}" >>"$manifest"
done <"$tmp"

qt=qtbase-everywhere-src-6.10.3.tar.xz
if [ "$copyleft" = 1 ]; then
    echo "fetch qtbase 6.10.3"
    fetch "$out/$qt" "https://download.qt.io/official_releases/qt/6.10/6.10.3/submodules/$qt" \
        sha256:383dc907816338f0cba72088a524c07458dfc69ce684ca9132fcc4fe91c24b0b
fi

(
    cd "$out"
    find . -type f ! -name SHA256SUMS ! -name '*.part' | sort | while read -r f; do
        printf '%s  %s\n' "$(hash_of sha256 "$f")" "${f#./}"
    done >SHA256SUMS
)
echo "$(wc -l <"$out/SHA256SUMS" | tr -d ' ') files, checksums in $out/SHA256SUMS"

if [ "$copyleft" = 1 ]; then
    mkdir -p "$root/build/release"
    release="$root/build/release/$(sed -n 's/^APP_NAME=//p' "$root/app.env")-$(cat "$root/VERSION")-windows-x64"
    : >"$tmp"
    awk -F'\t' -v list="$tmp" '$2 ~ /GPL|MPL/ {
        n = split($2, choices, / OR |\//)
        copyleft = 1
        for (i = 1; i <= n; i++) if (choices[i] !~ /GPL|MPL/) copyleft = 0
        if (copyleft) print $5 >list
        else print "not in the copyleft tar, a permissive choice: " $1 " " $3 " (" $2 ")"
    }' "$manifest"
    echo "$qt" >>"$tmp"
    tar --owner 0 --group 0 -cf "$release-copyleft-sources.tar" -C "$out" -T "$tmp"
    cp "$manifest" "$release-SOURCES.tsv"
    echo "$(wc -l <"$tmp" | tr -d ' ') archives in $release-copyleft-sources.tar, every part in $release-SOURCES.tsv"
fi
