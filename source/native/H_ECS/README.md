# H_ECS

Native predictive and prospective computation for Elpis.

H_ECS provides compact action-conditioned state evolution,
feedback control and bounded evaluation of candidate
interventions.

The component does not own caller state, execute actions,
allocate heap storage, schedule workers or acquire
intervention authority.

## Build

    sh build.sh /path/to/external/build

The core uses C99, a C compiler, a static archiver and
the standard mathematical library.

No mandatory Rust, Python, Blood, GPU or SIMD dependency
is introduced by the native library.

CC and AR may be overridden. OPT selects optimization
and defaults to -O2.

Public headers are available under include/elpis.

## Qualification

The build produces three standalone regression executables:

- planner_qual
- prospect_qual
- bound_qual

See docs/QUALIFICATION.md for scope and limitations.

The research/temporal directory contains conserved
experimental references. These are not part of the
production-facing static library.

## Ownership

All state, coefficient storage, revisions, objectives,
action sequences and execution admission are caller-owned.

Callers must serialize publication, evaluation, proposal
validation and their own intervention admission.

A successful proposal is advisory. It is not an execution
right or an exactly-once transaction.

No automatic Geodome, CGC, TBCC or Platonic Core
integration is enabled by this component.
