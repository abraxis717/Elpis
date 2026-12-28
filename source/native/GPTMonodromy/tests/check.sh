"$CC" "${flags[@]}" "$m/tests/verify.c" build/libcr5_production.a -lm -o verify
./verify >verify.log
python3 "$m/tests/oracle.py" verify.log
grep -E 'NONFLAT|^V=|VERIFY' verify.log
"$CC" "${flags[@]}" "$m/tests/bench.c" build/libcr5_production.a -lm -o bench
./bench >bench.log
grep -v '^RAW' bench.log >summary.log
cat summary.log
if [[ $(uname -s) = Linux && ${SAN:-1} = 1 ]]; then
    "$CC" "${flags[@]}" -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
        "$m/tests/verify.c" "$n/GPTMonodromy/src/m0.c" build/libcr5_production.a -lm -o verify-san
    export ASAN_OPTIONS=${ASAN_OPTIONS:-detect_leaks=0}
    ./verify-san >san.log
    cmp verify.log san.log
    source "$m/tests/sanitize.sh"
fi
python3 - <<'PY'
from pathlib import Path
from hashlib import sha256
for f in ['debug.log','release.log','san-owner.log']:
    if not Path(f).exists():continue
    rows=sorted(l[l.index('IMAGE CELLS='):] for l in Path(f).read_text().splitlines(True) if 'IMAGE CELLS=' in l)
    digest=sha256(''.join(rows).encode()).hexdigest()
    assert len(rows)==32 and digest=='f4235cc14cc4d70f2ef9150f287d3a2ab990825cea1ef05663a0b17090655b24'
    print(f,'R3_PARITY',digest)
PY
