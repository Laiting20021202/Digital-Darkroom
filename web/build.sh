#!/usr/bin/env bash
# Run after sourcing emsdk_env.sh. No runtime CDN or network dependencies.
set -euo pipefail
cd "$(dirname "$0")/.."
out="$PWD/build/web"
cache="${1:-$PWD/build/web-cache}"
mkdir -p "$cache" "$out"
cache=$(cd "$cache" && pwd)
bash web/build-codec.sh "$cache"
em++ -std=c++20 -O3 -fexceptions -Icore -Iipad/Engine/include \
  core/render.cpp core/geometry.cpp ipad/Engine/Bridge.cpp web/bridge.cpp \
  -Wl,--whole-archive "$cache/codec.a" -Wl,--no-whole-archive \
  -sMODULARIZE -sEXPORT_ES6 -sENVIRONMENT=worker -sFILESYSTEM=0 \
  -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=1073741824 -sSTACK_SIZE=4194304 \
  -sEXPORTED_FUNCTIONS=_malloc,_free,_dd_photo,_dd_release_photo,_dd_release_recipe,_dd_curve,_dd_guide,_dd_size,_dd_native_size,_dd_position,_dd_sample,_dd_band,_dd_band_weights,_dd_preview,_dd_preview_region,_dd_rows,_dd_encode \
  -sEXPORTED_RUNTIME_METHODS=HEAPU8,HEAP32,HEAPF32,HEAPF64,stringToNewUTF8,UTF8ToString \
  -o "$out/engine.js"
python3 web/pack.py
