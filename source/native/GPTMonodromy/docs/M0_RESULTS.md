# M0 qualification notes

## Benchmark results

Linux x86_64, AMD EPYC 9V74, GCC 14.2 -O2 C11 with contraction and fast math off, Rust 1.89.0 release. C uses CLOCK_MONOTONIC, Rust uses Instant. Nanoseconds below are p50 / p95 / p99. C uses 1,024 samples of 32 calls after 32 warmup batches with rotating arm order. Rust measures 512 individual calls per length, with turn setup outside timing. Batch tails and individual call tails are different quantities. This was a shared host with substantial scheduling noise.

| Arm | Three arcs | 512 arcs |
|---|---:|---:|
| Direct, endpoint and sheet supplied | 1.88 / 2.19 / 3.16 | 2.81 / 3.16 / 4.09 |
| Walk with endpoint alone | 12.19 / 12.53 / 19.41 | 1121 / 3008 / 6584 |
| Three-state FSM | 11.28 / 12.81 / 22.22 | 1307 / 3005 / 6070 |
| Identity | 17.53 / 18.47 / 25.34 | 1263 / 3242 / 8898 |
| Pure gauge | 22.53 / 23.78 / 33.81 | 1827 / 4249 / 9355 |
| Sparse M | 18.47 / 19.09 / 27.84 | 1447 / 3408 / 10815 |
| Dense M | 18.47 / 19.41 / 31.91 | 2093 / 4376 / 13152 |
| One byte per edge | 19.09 / 19.72 / 31.31 | 2184 / 4846 / 14285 |
| nanoGPT through owner | 570 / 611 / 621 | 1943 / 39741 / 67672 |

C uses prefixes of repeated AB. All walkers check the same directed endpoints. Direct has advance knowledge of the result. The FSM computes one sheet, while M additionally computes a reusable permutation. Dense and edge controls call checked table helpers, so timings include different call overhead. The owner uses closed cancellation pairs at even lengths, A at three, and starts at code 1 for the one-edge return. Only the root is resident. The owner measurement includes serialized dispatch, evidence checks, committed read and result construction. Zero arcs measures a complete read with no traversal. See summary.log and release.log for all lengths, including 0, 1, 8, 32 and 128.

The index took 117,493 µs to construct once and reported 18,414,350 payload bytes. The two optional tables used 864,000 and 432,000 bytes and took 3,726 and 2,923 µs to populate. The fixed M profile needs two 32-bit arc IDs and two 8-bit labels, 10 logical bytes plus 60 shared bytes of S3 tables. The compiler can fold constants into instructions. This is data accounting, not an RSS observation. There is no runtime profile builder for these constants. Reconstruction was verified through repeated indexed traversal. Random lookup controls exercise larger working sets without hardware cache counters. They include random generation and a volatile sink. Sparse arc labeling includes physical endpoint retrieval, whereas raw table loads omit it. Their timings do not isolate cache effects. Composition and arc medians were 2.37 and 9.14 ns including loop overhead.

GCC stack frames in bytes were 8 for the caller, 112 for the resolver and 2672 for the owner adapter. Existing nested calls include cb_lookup at 4624 and ct_read at 4432, reached sequentially. The frame sizes do not establish peak thread usage. The caller supplies up to 2048 bytes of arc IDs. No per-request graph or cell allocation occurs. The Linux link audit intercepts native malloc, calloc, realloc and ngpt_infer during the M0 call only. This does not measure unrelated library allocations.

The FSM is sufficient for a single requested channel. Sparse M avoids the dense labels and retains the operator for reuse, but the same two exceptional edges can drive an equally sparse FSM. There is no demonstrated performance or semantic advantage over that control. A precomputed direct address is substantially cheaper. No performance threshold was imposed.

## Research decisions and pins

Reference review used paper summaries and targeted definitions, source and architecture excerpts. No external implementation was incorporated.

- Liu, https://arxiv.org/abs/2611.04377v1 and https://github.com/ERHUTUZI123/monodromy/tree/cb31794c8417515d4e9e439da9a87a8ddaeb4568 including docs/architecture.md motivate separating retained branch state from word choice. M0 only has a finite action. No logarithmic continuation or analytic decision procedure is implied.
- https://github.com/abraxis717/HexaFlake/tree/5ef53759af570e2ea56ff10f5f79613532d1e210 provides the aperture-seven context. Native rank codes and actual adjacency control the experiment.
- https://arxiv.org/abs/2101.04768v1 motivates checking local coverage. Each base arc acts bijectively and has a unique lift from each starting sheet. The edge-coloring result is unnecessary here.
- https://arxiv.org/abs/1110.5038v5 and https://arxiv.org/abs/2501.17135v1 concern voltage and lifting problems with abelian hypotheses. M0 directly tests the directed inverse convention and makes no abelian classification assumption for S3.
- https://arxiv.org/abs/1610.09051v3 motivates the pure gauge control. https://arxiv.org/abs/2104.10277v3 motivates ordered boundary products. M0 implements no differential calculus.
- https://arxiv.org/abs/2007.06438v1 and https://arxiv.org/abs/2012.05378v6 use graph homotopy conventions with additional moves. Here graph paths are ordinary one-complex walks with inverse cancellation. Filling a triangle is a separate relation.
- https://leanprover-community.github.io/mathlib4_docs/Mathlib/Topology/Homotopy/Lifting.html and https://github.com/leanprover-community/mathlib4/blob/b7808c32e98265187e4a9da8ff7380cebbf94efc/Mathlib/Topology/Homotopy/Lifting.lean inform endpoint and lift uniqueness checks. No machine-checked proof is claimed.
- https://encyclopediaofmath.org/wiki/Monodromy_transformation and https://www.math.uchicago.edu/~may/CONCISE/ConciseRevised.pdf supply the loop-action and covering-space conventions. The graph and filled surface must be kept separate.
