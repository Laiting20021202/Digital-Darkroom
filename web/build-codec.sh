#!/usr/bin/env bash
# Build in a private cache, not the source tree. Source archives are pinned.
set -euo pipefail
repo=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$1"
cd "$1"
jobs=${DD_BUILD_JOBS:-4}
fetch() {
    local archive="$1.tar.gz"
    if [[ ! -f "$archive" ]]; then
        curl -fsSL --retry 3 "$2" -o "$archive.part"
        mv "$archive.part" "$archive"
    fi
    echo "$3  $archive" | sha256sum -c -
    if [[ ! -d "$1" ]]; then tar xzf "$archive"; fi
}
raw=LibRaw-0.22.3
jpg=libjpeg-turbo-3.1.3
fetch "$raw" "https://www.libraw.org/data/$raw.tar.gz" \
    789f3c33466210a1a0907f747a97c715d21bbf4af712f257fcbbd90111b227e4
fetch "$jpg" https://codeload.github.com/libjpeg-turbo/libjpeg-turbo/tar.gz/refs/tags/3.1.3 \
    3a13a5ba767dc8264bc40b185e41368a80d5d5f945944d1dbaa4b2fb0099f4e5
if [[ ! -f jpeg/libjpeg.a || "$jpg.tar.gz" -nt jpeg/libjpeg.a ]]; then
    emcmake cmake -S "$jpg" -B jpeg -DCMAKE_BUILD_TYPE=Release -DENABLE_SHARED=OFF \
        -DWITH_TURBOJPEG=OFF -DWITH_SIMD=OFF -DWITH_TOOLS=OFF -DWITH_TESTS=OFF
    cmake --build jpeg --parallel "$jobs" --target jpeg-static
fi

# Use the upstream portable, single-threaded target's translation unit list.
flags=(-O3 -fexceptions -DLIBRAW_NOTHREADS -DUSE_JPEG "-I$PWD/$raw" "-I$PWD/$jpg/src" "-I$PWD/jpeg")
if [[ ! -f raw/complete || "$raw.tar.gz" -nt raw/complete || jpeg/libjpeg.a -nt raw/complete ]]; then
    mkdir -p raw
    (
        cd raw
        sed -n '/^lib_libraw_a_SOURCES =/,/^$/p' "../$raw/Makefile.am" |
            grep -oE 'src/[[:alnum:]_/]+\.cpp' | sed "s|^|../$raw/|" |
            xargs -P "$jobs" -n1 em++ -std=c++17 -w "${flags[@]}" -c
        touch complete
    )
fi
# Generate profile data from the native desktop implementation. Only the host
# compiler needs JPEG/TIFF headers and the host LittleCMS library.
c++ -std=c++20 -O2 -ffunction-sections -fdata-sections -DDD_BUILD_PROFILES \
    "$repo/web/codec.cpp" -Wl,--gc-sections -llcms2 -o make-profiles
./make-profiles > profiles.inc
em++ -std=c++20 "${flags[@]}" -I. -c "$repo/web/codec.cpp" -o codec.o
em++ -std=c++20 "${flags[@]}" -c "$repo/core/raw.cpp" -o core-raw.o
cp jpeg/libjpeg.a codec.a
emar rcs codec.a raw/*.o core-raw.o codec.o
