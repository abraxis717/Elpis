# Linux only. Link the native sanitizer runtimes into the Rust test binary.
cat > cc-san <<'SH'
#!/bin/sh
exec "$M0_CC" -I"$M0_INCLUDE" -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -fstack-usage "$@"
SH
chmod +x cc-san
export M0_CC="$CC"
CC="$out/cc-san" bash "$r/build_production.sh" "$out/source" "$out/instrumented" >san-build.log
"$out/cc-san" "${flags[@]}" -c "$n/GPTMonodromy/src/m0.c" -o instrumented/m0.o
"$out/cc-san" "${flags[@]}" -c "$n/nanoGPT/src/gptmonodromy_address.c" -o instrumented/address.o
ar rcs instrumented/libcr5_production.a instrumented/{m0,address}.o
export RUSTFLAGS="-L native=$out/instrumented -C link-arg=-lasan -C link-arg=-lubsan -C link-arg=-no-pie"
cargo test --offline --manifest-path "$r/Cargo.toml" --lib --release --no-run --message-format=json >artifacts.jsonl
binary=$(python3 -c 'import json,sys; print(next(v["executable"] for v in map(json.loads,sys.stdin) if v.get("executable")))' <artifacts.jsonl)
LD_PRELOAD=$("$CC" -print-file-name=libasan.so) "$binary" --test-threads=1 --nocapture >san-owner.log 2>&1 || { tail -20 san-owner.log; exit 1; }
grep -q M0_OWNER=PASS san-owner.log
grep '15 passed; 0 failed' san-owner.log
for f in instrumented/*.o; do
    nm "$f" >symbols.tmp
    grep -q __asan symbols.tmp
    # Immutable image provider has no required UBSAN handlers.
    # Both sanitizer compiler flags remain mandatory.
    if grep -q __ubsan symbols.tmp; then
        echo "$(basename "$f") ASAN=YES UBSAN=YES"
    elif [ "$(basename "$f")" = geodome_embedded.o ]; then
        echo "geodome_embedded.o ASAN=YES UBSAN=NO_HANDLER_REQUIRED"
    else
        echo "Missing UBSAN handlers: $f" >&2
        exit 1
    fi
done >instrumentation.log
test "$(wc -l <instrumentation.log)" -eq 21
test "$(grep -c '^geodome_embedded\.o ASAN=YES UBSAN=' instrumentation.log)" -eq 1
test "$(grep -v '^geodome_embedded\.o ' instrumentation.log | grep -c ' ASAN=YES UBSAN=YES$')" -eq 20
cat instrumentation.log
