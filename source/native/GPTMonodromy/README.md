# GPTMonodromy — native finite transport primitive (M1)

Experimental deterministic S3 transport over the existing Geodome edge graph.
The canonical primitive is `include/elpis/gptmonodromy.h` and `src/m0.c`.
The native nanoGPT entry lives at `../nanoGPT/src/gptmonodromy_address.c`.
The coordinator owner adapter is in `integration/owner.inc`: it is explicitly
opt-in for qualified tests and is NOT automatically activated by the sealed
16-translation-unit production archive. This is a separate native substrate,
not the PyTorch tower and not a new inference/governor authority.

## Reproduce

From the Elpis repository root:

```sh
CC=clang bash source/native/GPTMonodromy/run.sh "$PWD"
```

This produces only disposable build trees outside the source checkout. It
compiles the existing 16-object production archive unchanged, then adds the
standalone S3 kernel and the nanoGPT-side deterministic caller to its test
archive. It injects the opt-in private Rust owner fixture into the temporary
copy only; no production coordinator or Rust source is altered.

The exact mathematical and mechanical M0 qualification (Linux and Darwin)
includes 216 S3 triples, 511 words, 1,533 starting-sheet cases, inverse and
order laws, actual Geodome traversal, owner-backed reads, and bitwise R3
numerical parity. Source: `docs/M0_RESULTS.md`.

M0 is a **graph-only** monodromy profile, not a flat connection over the
filled spherical surface. Its six operations can also be represented by an
ordinary finite-state machine. No trained policy, autonomous route selection,
semantic meaning for row channels or universal-memory property is claimed.

## Ownership

Geodome owns physical identities; RuntimeCore owns serialized committed
state, evidence and transactional admission; CGC retains its existing banks;
H_ECS retains independent proposal/admission authority. The S3 kernel itself
cannot publish or mutate any of these systems. The experimental owner adapter
returns a complete committed row with a logical sheet tag only after
snapshot, locator and evidence validation.

All code remains portable C11 with optional Rust owner tests. No mandatory
GPU, PyTorch, Lean or network dependency. M1 is a qualified research primitive,
not a production runtime extension or deployment authorization.
