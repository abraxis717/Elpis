#!/usr/bin/env bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd -P)"

if [ "$#" -lt 1 ] || [ "$#" -gt 2 ]; then
    echo "Usage: bash build.sh OUTPUT_DIRECTORY [O0|O2]"
    exit 2
fi

OUT="$1"
OPT="${2:-O2}"
CC="${CC:-cc}"
AR="${AR:-ar}"

case "$OPT" in
    O0|O2) ;;
    *)
        echo "Unsupported optimization: $OPT"
        exit 2
        ;;
esac

mkdir -p "$OUT"
OUT="$(cd "$OUT" && pwd -P)"

case "$OUT/" in
    "$ROOT/"*)
        echo "Build output must be outside source tree"
        exit 2
        ;;
esac

mkdir -p "$OUT/obj"

FLAGS=(
    -std=c99
    "-$OPT"
    -Wall
    -Wextra
    -Wpedantic
    -fno-fast-math
    -ffp-contract=off
    -I"$ROOT/include"
    -I"$ROOT/include/elpis"
)

UNITS=(
    hecs
    hecs_bound
    hecs_compact_placeholder
    hecs_control
    hecs_identify
    hecs_publish
    hecs_prospect
    hecs_temporal
    hecs_admission
)

OBJECTS=()

for UNIT in "${UNITS[@]}"; do
    # Compact planning resides in hecs.c.
    if [ "$UNIT" = hecs_compact_placeholder ]; then
        continue
    fi

    "$CC" "${FLAGS[@]}" \
        -c "$ROOT/src/$UNIT.c" \
        -o "$OUT/obj/$UNIT.o"

    OBJECTS+=("$OUT/obj/$UNIT.o")
done

# Recreate archive to prevent obsolete object retention.
rm -f "$OUT/libhecs.a"

"$AR" rcs "$OUT/libhecs.a" "${OBJECTS[@]}"

TESTS=(
    planner_qual
    prospect_qual
    bound_qual
    temporal_qual
    admission_qual
    composition_qual
)

for TEST in "${TESTS[@]}"; do
    "$CC" "${FLAGS[@]}" \
        "$ROOT/tests/$TEST.c" \
        "$OUT/libhecs.a" \
        -lm \
        -o "$OUT/$TEST"
done

echo "BUILD=PASS"
echo "OPTIMIZATION=$OPT"
echo "COMPILER=$CC"
echo "NATIVE_UNITS=${#OBJECTS[@]}"
echo "QUALIFICATION_RUNNERS=${#TESTS[@]}"


# R1B_FUNNEL_BUILD: independently owned H_ECS admission facility.
(
    set -euo pipefail
    FROOT="$(cd "$(dirname "$0")" && pwd -P)"
    FOUT="$(cd "$1" && pwd -P)"
    FOPT="${2:-O2}"
    FCC="${CC:-cc}"

    "$FCC" -std=c99 "-$FOPT" \
        -Wall -Wextra -Wpedantic -Werror \
        -fno-fast-math -ffp-contract=off \
        -I"$FROOT/include/elpis" \
        -c "$FROOT/src/hecs_funnel.c" \
        -o "$FOUT/hecs_funnel.o"

    ar rcs "$FOUT/libhecs.a" "$FOUT/hecs_funnel.o"

    "$FCC" -std=c99 "-$FOPT" \
        -Wall -Wextra -Wpedantic -Werror \
        -I"$FROOT/include/elpis" \
        "$FROOT/tests/funnel_qual.c" \
        "$FOUT/libhecs.a" -lm \
        -o "$FOUT/funnel_qual"

    "$FOUT/funnel_qual"

    echo "HECS_FUNNEL_BUILD=PASS"
)
