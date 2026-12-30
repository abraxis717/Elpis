#!/usr/bin/env bash
set -euo pipefail
m=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$1" && pwd)
out=$(mktemp -d "${TMPDIR:-/tmp}/elpis-m0.XXXXXXXX")
echo "EVIDENCE=$out"
cd "$out"
if ! command -v sha256sum >/dev/null; then
    sha256sum(){ shasum -a 256 "$@"; }
fi
test -f "$repo/source.sha256"
cp -R "$repo/source" "$out/source"
n=$out/source/native
r=$n/runtime
export CC=${CC:-clang}
flags=(-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off -fvisibility=hidden -fPIC -fstack-usage -I"$r" -I"$n/geodome/src" -I"$n/GPTMonodromy/include" -I"$n/GPTMonodromy/integration")
while read -r d; do flags+=("-I$d" "-I$d/elpis"); done < <(find "$n" -name include -type d)
{ uname -sm; if [ -r /proc/cpuinfo ]; then grep -m1 'model name' /proc/cpuinfo || true; elif [ "$(uname -s)" = Darwin ]; then sysctl -n machdep.cpu.brand_string 2>/dev/null || uname -m; fi; "$CC" --version; rustc -V; cargo -V; } >host.log
cat > stackcc <<'SH'
#!/bin/sh
exec "$M0_CC" -fstack-usage -I"$M0_INCLUDE" "$@"
SH
chmod +x stackcc
export M0_CC="$CC"
export M0_INCLUDE="$n/GPTMonodromy/include"
CC="$out/stackcc" bash "$r/build_production.sh" "$out/source" "$out/build" >build.log
export RUSTFLAGS="-L native=$out/build"
if [[ $(uname -s) = Linux && ${AUDIT:-1} = 1 ]]; then
    "$CC" "${flags[@]}" -c "$m/tests/audit.c" -o audit.o
    ar rcs build/libcr5_production.a audit.o
    for f in malloc calloc realloc ngpt_infer ngpt_address_read; do
        RUSTFLAGS+=" -C link-arg=-Wl,--wrap=$f"
    done
    export RUSTFLAGS
    cargo test --offline --manifest-path "$r/Cargo.toml" --lib --release m0_owner -- --nocapture >audit.log 2>&1 || { tail -25 audit.log; exit 1; }
    grep 'M0_AUDIT' audit.log
    ar d build/libcr5_production.a audit.o
    export RUSTFLAGS="-L native=$out/build"
fi
for profile in debug release; do
    args=()
    if [ "$profile" = release ]; then args+=(--release); fi
    cargo test --offline --manifest-path "$r/Cargo.toml" --lib ${args[@]+"${args[@]}"} -- --nocapture --test-threads=1 >"$profile.log" 2>&1 || { tail -35 "$profile.log"; exit 1; }
    grep -q 'M0_OWNER=PASS' "$profile.log"
    grep -q 'M2B_CONTROLS=PASS' "$profile.log"
    grep -q NANOGPT_OWNER_INFERENCE=PASS "$profile.log"
    grep -q '59 passed; 0 failed' "$profile.log"
    grep -E 'OWNER_NS|M0 |M0_OWNER|test result:' "$profile.log"
done
source "$m/tests/check.sh"
grep -hE "(m0_resolve|ngpt_address_read|m0_owner_read|ct_read|cb_lookup)[[:space:]]" build/*.su >stack.log
sha256sum *.log >evidence.sha256
echo 'M0_CHECKS=PASS'
