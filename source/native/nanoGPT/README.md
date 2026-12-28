# nanoGPT — native C/RS harness governor (experimental)

This component supplies a **real, tiny causal transformer inference path**
(2 layers, 2 attention heads, width 16, context 16, vocabulary 64,
4 operational modes) and one serialized owner admission funnel shared by
H_ECS prospective actions, bank publication and governor mode changes.

It deliberately does **not** contain trained weights, an autonomous policy,
RuntimeCore write authority, a scheduler, a heap allocator, Platonic Core
or model-specific Elpis tower code. All weights, scratch and state are
caller-owned. Inference is event-driven and bounded. The governor defaults
to refusal unless weights were separately trained and qualified; marking
`qualified=1` is an owner assertion, not a proof.

## Single-door contract

`hecs_funnel_observe` takes a current snapshot from the real owner.
`hecs_funnel_admit` **re-samples** the actual owner revisions inside the
same synchronous call that applies the write. It additionally checks the
actual H_ECS bank slot revision and CGC coefficients lineage. Both the
H_ECS selected action and governor mode changes use the **same entry**.
The H_ECS bank can also be published through this entry.

`hecs_funnel_request` is a tagged union by convention: action requests
carry an existing `hecs_proposal`, mode requests carry the governor's
mode, and bank requests carry `hecs_publication`. All share the same
revision envelope. A residual is an observational stimulus, never an
independent execution capability.

**Concurrency qualification is not claimed.** Every writer of the
controlled owner/slot must be serialized by the real RuntimeCore owner.
Direct legacy `hecs_slot_publish` calls bypass this funnel and therefore
must be removed from integrated write paths. If true parallel writers
are introduced, an external lock or equivalent owner-mailbox is required
around snapshot+admission; this module does not invent a lock-free
atomicity claim. Action callbacks must be synchronous and all-or-nothing.

This module is experimental and separately compiled: historical H_ECS
manifest and production Elpis source authority are unchanged.

## Build

From this directory, with the canonical Elpis source layout present:

```sh
bash build.sh /external/output
```

This builds and tests the isolated funnel and governor on a C99 compiler.
A separate production export/allowlist qualification is required before
merge or deployment. The legacy 8 GiB/DDR3 thermal/latency target remains
unqualified.


## R1B ownership separation

The admission funnel is owned and built by `../H_ECS`.
nanoGPT consumes that facility through the H_ECS library.
H_ECS does not depend on nanoGPT or its weights.

RuntimeCore integration and exclusive operational admission
remain subsequent qualification gates.
