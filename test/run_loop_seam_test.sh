#!/bin/bash
# The loop wrap's seam (flutter_soloud local patch "loop wrap scratch"): a held
# looped voice through the real mixer on the null backend, 20 passes at six
# speeds and two resamplers, no step beyond the sine's own slope; and the wrap
# lands on the exact loop-start frame. macOS (bash 3.2) and Linux.
set -e
REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_ROOT"
OUT="${TMPDIR:-/tmp}/loop_seam_test"
MP3="${TMPDIR:-/tmp}/loop_seam_dr_mp3.cpp"
printf '#define DR_MP3_IMPLEMENTATION\n#define DR_MP3_NO_STDIO\n#define DR_MP3_FLOAT_OUTPUT\n#include "dr_mp3.h"\n' > "$MP3"
c++ -std=c++17 -O2 -pthread \
    -DWITH_NULL -DNO_XIPH_LIBS \
    -I src/soloud/include -I src/soloud/src/audiosource/wav \
    -o "$OUT" \
    test/loop_seam_test.cpp "$MP3" \
    src/soloud/src/core/*.cpp \
    src/soloud/src/backend/null/soloud_null.cpp \
    src/soloud/src/audiosource/wav/soloud_wav.cpp \
    src/soloud/src/audiosource/wav/dr_impl.cpp
"$OUT" --check
