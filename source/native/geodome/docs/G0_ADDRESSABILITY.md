# G0 — Sparse native Geodome addressability

## Scope

G0 establishes deterministic geometric addressability and
a sparse, generation-aware residency directory for exactly
10,000,000 logical byte positions.

The production topology backend is portable C11 and does
not require a GPU, external topology image, neural weights
or training.

The dense implementation remains available as a historical
reference. It is not linked into the sparse production archive.

## Topology

- Vertices: 144002
- Faces: 288000
- Undirected edges: 432000
- Directed arcs: 864000
- Address radix: 7
- Address depth: 7
- Immutable packed image: 648010 bytes
- Procedural geometry tables: 306 bytes
- Qualified per-owner heap: 72044 bytes
- Complete topology payload: 720360 bytes

The production constructor borrows immutable embedded
address storage. Explicit external image imports retain
owned-copy semantics.

Canonical embedded image SHA-256:

9d8a9cc9207acc4bcdad2b9419ff901d4e29bddb7a36f0b2878937b9bb8dc74b

## Context directory

The directory supports page sizes of 64, 128, 256, 512,
1024 and 4096 bytes.

The provisional 1024-byte page configuration occupies
240288 bytes of directory metadata at full occupancy.

Combined topology and directory metadata: 960648 bytes.

This accounting excludes actual byte payloads, KV tensors,
allocator overhead, executable code and accelerator storage.

The directory is an independently qualified native component.
It is not yet attached to the production runtime owner.

## Qualification

Darwin x86_64, Intel Core i5-8257U, strict C11.

- Exhaustive canonical public API parity.
- 10000000 geometric address roundtrips per profile.
- 60000000 geometric residency resolutions per profile.
- Six page-size configurations.
- Relocation, eviction, restoration and generation checks.
- ASAN and UBSAN component qualification.
- Six constructor allocation failure arms.
- Sixty-four repeated constructor lifecycles.
- Zero outstanding tracked constructor allocations.
- Thirty historical owner tests across debug and release.
- 1440 Cartesian residency arms across debug and release.
- Exact historical R3 numerical image parity.
- Exact historical M1 monodromy verification parity.

Historical R3 numerical image SHA-256:

f4235cc14cc4d70f2ef9150f287d3a2ab990825cea1ef05663a0b17090655b24

Historical M1 verification SHA-256:

bc79af9a2f128e76bd3c1470739e3cb644d6b54aaa15e9a07fc1b7954a50339c

Maximum qualified runtime component residency:
12056592 bytes, excluding the independent context directory.

Exact reduction against the dense reference:
17693990 bytes.

## Outstanding boundaries

This tranche does not establish payload ownership, shared
memory leases, concurrent publication, KV storage,
HARP consumption or neural retrieval quality.

The directory requires caller-serialized mutation.
Generation checks do not constitute a payload lifetime lease.

Linux integration sanitizers, hosted CI and older hardware
qualification remain separate gates.

No deployment or production promotion is asserted.
