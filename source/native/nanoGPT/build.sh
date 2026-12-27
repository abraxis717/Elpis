#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")" && pwd -P)"
HECS="$(cd "$ROOT/../H_ECS" && pwd -P)"
if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "Usage: bash build.sh OUTPUT_DIRECTORY [O0|O2]" >&2
    exit 2
fi
OUT="$1"
OPT="${2:-O2}"
case "$OPT" in O0|O2) ;; *) echo "Unsupported optimization" >&2; exit 2;; esac
mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)"
case "$OUT/" in "$ROOT/"*|"$HECS/"*)
    echo "Build output must be outside both source trees" >&2;exit 2;; esac
CC="${CC:-cc}"
FLAGS=(-std=c99 "-$OPT" -Wall -Wextra -Wpedantic -Werror
       -fno-fast-math -ffp-contract=off -I"$ROOT/include/elpis" -I"$HECS/include/elpis")
# H_ECS independently qualified production-facing objects are consumed
# without modifying their source or manifest.
bash "$HECS/build.sh" "$OUT/hecs" "$OPT"
for test in funnel nanogpt; do
    "$CC" "${FLAGS[@]}" \
        "$ROOT/src/hecs_funnel.c" "$ROOT/src/nanogpt.c" \
        "$ROOT/tests/${test}_qual.c" "$OUT/hecs/libhecs.a" -lm \
        -o "$OUT/${test}_qual"
    "$OUT/${test}_qual"
done
echo 'NANOGPT_BUILD=PASS'
echo "OPTIMIZATION=$OPT"
