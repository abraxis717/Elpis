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
cp "$m/integration/bridge.h" "$n/runtime/"
cp "$m/include/m0.h" "$r/"
cat "$m/integration/owner.inc" >> "$r/cr5_borrowed_coordinator.c"
python3 - "$r/src/cognitive_native.rs" "$m/tests/owner.rs" <<'PY'
import sys,pathlib
p,t=map(pathlib.Path,sys.argv[1:])
s=p.read_text()
a='    #[test]\n    fn transport_mutation()'
assert s.count(a)==1
p.write_text(s.replace(a,t.read_text()+'\n'+a))
PY
export CC=${CC:-clang}
flags=(-std=c11 -O2 -Wall -Wextra -Wpedantic -Werror -fno-fast-math -ffp-contract=off -fvisibility=hidden -fPIC -fstack-usage -I"$r" -I"$n/geodome/src" -I"$n/GPTMonodromy/include")
while read -r d; do flags+=("-I$d" "-I$d/elpis"); done < <(find "$n" -name include -type d)
{ uname -sm; grep -m1 'model name' /proc/cpuinfo || true; "$CC" --version; rustc -V; cargo -V; } >host.log
cat > stackcc <<'SH'
#!/bin/sh
exec "$M0_CC" -fstack-usage -I"$M0_INCLUDE" "$@"
SH
chmod +x stackcc
export M0_CC="$CC"
export M0_INCLUDE="$n/GPTMonodromy/include"
CC="$out/stackcc" bash "$r/build_production.sh" "$out/source" "$out/build" >build.log
"$CC" "${flags[@]}" -c "$n/GPTMonodromy/src/m0.c" -o m0.o
"$CC" "${flags[@]}" -c "$n/nanoGPT/src/gptmonodromy_address.c" -o address.o
ar rcs build/libcr5_production.a m0.o address.o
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
    cargo test --offline --manifest-path "$r/Cargo.toml" --lib "${args[@]}" -- --nocapture --test-threads=1 >"$profile.log" 2>&1 || { tail -35 "$profile.log"; exit 1; }
    grep -q 'M0_OWNER=PASS' "$profile.log"
    grep -q NANOGPT_OWNER_INFERENCE=PASS "$profile.log"
    grep -q '15 passed; 0 failed' "$profile.log"
    grep -E 'OWNER_NS|M0 |M0_OWNER|test result:' "$profile.log"
done
source "$m/tests/check.sh"
grep -hE "(m0_resolve|ngpt_address_read|m0_owner_read|ct_read|cb_lookup)[[:space:]]" build/*.su m0.su address.su >stack.log
sha256sum *.log >evidence.sha256
echo 'M0_CHECKS=PASS'
