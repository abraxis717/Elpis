# FuryanLocusOracle — native successor R1

Furyan is a bounded deterministic relational witness resolver.
It is not a learned governor, persistent scheduler or
independent execution authority.

## Operational contract

- Maximum 60 operations, nine ranks and 480 loci.
- Explicit injective operation-to-physical-port binding.
- Sixty directed ports across twelve exceptional Geodome anchors.
- Proper rotational A5 action, separate from S3 transport.
- Fuel-bounded SAT, UNSAT and INDETERMINATE resolution.
- Independently verified revision-bound certificates.
- RuntimeCore retains exclusive transaction authority.
- Generic multi-operation resolution is advisory.
- Effectful execution is qualified for single-port operations.
- Operational state remains volatile and bounded.

## Darwin qualification

- Ordinary runtime: 67 debug and release tests.
- Integrated native ASAN/UBSAN: 67 tests.
- Allocation-instrumented runtime: 69 tests.
- Native production archive: 30 translation units.
- Allocation measurement: 10256 abort and 10256 commit turns.
- Explicit native and Rust allocator operations: zero.
- Largest individual native stack frame: 37176 bytes.
- Dynamic stack records: zero.
- Separate latency experiments: 30000 abort and 30000 commit cycles.
- Median-run lifecycle p99: 36135 ns abort, 43643 ns commit.

## Qualification limits

Allocation measurements cover the executing thread and
explicit instrumented allocator operations. They exclude
owner construction, teardown and external library internals.
Rust sanitizer instrumentation, LeakSanitizer and cumulative
stack high-water are not qualified.

Historical Python R0 contract material was unavailable.
This implementation is a native R1 successor, not a claim
of historical R0 wire or digest compatibility.

Linux successor CI remains required. No deployment authority
or multi-operation effectful execution is introduced.
