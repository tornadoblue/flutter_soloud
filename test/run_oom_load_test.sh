#!/bin/bash
# A sound too big for the heap is refused and what plays plays on (flutter_soloud
# local patch "out of memory refused"). wasm with a 128 MB heap under node,
# where malloc really answers 0; needs emsdk (EMSDK_ENV=<emsdk_env.sh>).
# macOS (bash 3.2) and Linux.
set -e
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_ROOT"
# shellcheck disable=SC1090
[ -n "${EMSDK_ENV:-}" ] && source "$EMSDK_ENV" >/dev/null 2>&1
OUT="${TMPDIR:-/tmp}/oom_load_test"
MP3="$OUT.dr_mp3.cpp"
printf '#define DR_MP3_IMPLEMENTATION\n#define DR_MP3_NO_STDIO\n#define DR_MP3_FLOAT_OUTPUT\n#include "dr_mp3.h"\n' > "$MP3"
em++ -std=c++17 -O2 -w -DWITH_NULL -DNO_XIPH_LIBS \
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=33554432 -sMAXIMUM_MEMORY=134217728 \
    -sSTACK_SIZE=4194304 -sENVIRONMENT=node \
    -I src/soloud/include -I src/soloud/src/audiosource/wav \
    test/oom_load_test.cpp "$MP3" \
    src/soloud/src/core/*.cpp \
    src/soloud/src/backend/null/soloud_null.cpp \
    src/soloud/src/audiosource/wav/soloud_wav.cpp \
    src/soloud/src/audiosource/wav/dr_impl.cpp \
    -o "$OUT.js"
node "$OUT.js"
