# Elpis Native Toolbox

Development-only Lean 4 implementation catalogue.

Toolchain: Lean 4.19.0.
Dependencies: bundled Lean and Std only.

## Qualified core

- Typed logical and physical addresses.
- Revision-specific evidence addresses.
- Typed implementation entities.
- Structured admission diagnostics.
- Deterministic list-based resolution.
- Transactional single-entity admission.
- Capacity refusal and rejected-state conservation.

## Evidence boundary

The current implementation operates on supplied entities.
It does not authenticate source hashes or compiler ASTs.

The list resolver is a reference implementation, not a
production-scale indexed catalogue.

The catalogue capacity currently bounds entry count only.
String byte limits, total payload limits and graph traversal
budgets remain future admission requirements.

This project is not linked into RuntimeCore.

## Build

Use the separately provisioned pinned Lean toolchain.

    lake build
    lake env lean ProofAudit.lean
    .lake/build/bin/toolbox

Do not publish .lake, executable files or generated caches.
