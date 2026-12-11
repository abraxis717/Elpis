# Platonic Core — private DEV integration contract (R7F1R1)

Qualified baseline: CR7 `182064efd19c00eb79e3698d0c16583d532bb11a`, derived RuntimeCore owner `PC_R7F1R1_20261211T090308Z.jb6eujgv`. This describes the qualified private interface, not a production ABI. R7F2 tests coexistence without changing the interface.

## Executor

`Core::structural_execute(&mut self, q: &[u8;2566], allowance: &[u32;5]) -> NativeResult<[u8;2820]>`

The caller provides a canonical known source and explicit task observations and programs. There is no neural dependency or natural-language parser. Use a valid attached owner with a current structural epoch, no active cognitive transaction or structural subturn, and an open native turn. Required allowance `[4096,8192,524288,131072,128]` (closure calls, joint assignments, joint DAG visits, candidate-pair products, source node evaluations). Three native read units and the shared structural slot are charged before request parsing after successful admission. Failure to admit must not be interpreted as mathematical impossibility. A malformed admitted task does not refund the allowance. Exactly one structural slot per turn; end the turn explicitly.

Input bytes (all offsets zero-based):

| Offset | Length | Field |
|---:|---:|---|
| 0 | 4 | Source catalogue ID (LE u32, 0..38) |
| 4 | 1089 | Task A |
| 1093 | 1089 | Task B |
| 2182 | 192 | Stage A DAG, 64 three-byte instructions |
| 2374 | 192 | Stage B DAG, 64 three-byte instructions |

Each task block contains `n:u8`, 1024 bytes row-major packed n*n binary operation table with zero tail, then two 32-byte observation tables (zero tail beyond n). Both source tables must equal the pinned native source. Carrier bound 32. Instruction `[0,x,0]` denotes a source literal in A or stage-A import in B; `[1,x,y]` denotes a product of strictly earlier nodes in the current stage. Exact canonical validation resides in the qualified kernel. No arbitrary source enrollment is available through this API.

Result PCO1 offsets: 0 magic (4), 4 owner/epoch scope (32), 36 ECS_C coordinate (80), 116 source commitment (32), 148 full raw task commitment (32), 180 reserved work vector (20), 200 both internal PGB1 digests (64), 264 both PCG1 requests (280), 544 computation result (2244), 2788 final SHA-256 commitment (32). All are canonical bytes, not native padding. Task commitment is SHA-256 of `elpis.platonic.executor.task.v1` concatenated with the complete input. Record commitment is SHA-256 of `elpis.platonic.executor.record.v1` concatenated with bytes 0..2787. These are content commitments, not signatures. Use a trusted owner and independently verify mathematical semantics as in the pinned `executor_oracle.py`. Do not trust a caller-provided digest alone. The result is inert and not a PGB1 publication ticket.

## Authority and separation

- RuntimeCore: exclusive owner and turn/transaction lifecycle.
- ECS_C: session/evidence authority; scope rotation required after authority transitions. Mathematical discovery is not evidence enrollment.
- Existing PGB1 catalogue APIs: `structural_goal_bound`, `structural_goal_validate`, `structural_goal_stage`, `structural_goal_publish`, `structural_goal_reject`, `structural_goal_read`, `structural_goal_read_at`, `structural_goal_find`. Explicit trusted operator publication only; 64 slots, no implicit eviction. Retrieval miss is not mathematical impossibility. Rotation/retirement invalidates previous scope.
- CGC: evidence-bound native adaptation, existing transaction commit/abort and work admission. Geodome unchanged. Mathematical adjacency/projection is not semantic or evidence authority.
- PCX1: explicit DEV historical checkpoint, offline verification and fresh-owner rediscovery/admission. No continuous runtime writes or restored authority.
- Neural caller: not part of this gate. A future adapter must derive valid observation contracts and programs from semantics and be separately qualified with the intended production model; no model-specific protocol or training prerequisite here.

Measured persistent component allocation for the qualified fixture: 20,395,096 bytes (not total RSS, executable or scratch). Fixed catalogue and bounded symbolic tasks; general neural cognition and end-to-end speedup are unqualified. The raw source executor was faster than abstract execution on prior small fixtures. Do not equate fewer raw source operations with lower total latency.

