#!/bin/bash
# Build & run the standalone master limiter correctness tests.
# Run from the flutter_soloud repo root.

set -e

REPO_ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_ROOT"

OUT="${TMPDIR:-/tmp}/master_limiter_test"

c++ -std=c++17 -O2 -Wall \
    -I src/soloud/include \
    -o "$OUT" \
    test/master_limiter_test.cpp src/filters/master_limiter.cpp

"$OUT"
