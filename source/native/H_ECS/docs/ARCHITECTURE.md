# Native architecture

## Predictive representations

The library provides two-coordinate action-conditioned
polynomial transitions.

| Family | FP64 coefficients | Payload |
|---|---:|---:|
| Affine | 8 | 64 bytes |
| Quadratic | 20 | 160 bytes |
| Shared cubic | 30 | 240 bytes |
| Independent cubic | 40 | 320 bytes |

The shared-cubic representation conserves the historical
microscopic forward polynomial through exact projection.
Other families provide independently fitted specializations.

## Computational faculties

Prediction:
    Bounded single-step state evolution.

Identification:
    Identification of a suitable controllable persistent
    affine mode, with refusal for unsuitable dynamics.

Control:
    Proportional and compensated feedback.

Prospect:
    Dense and compact candidate trajectory evaluation.

Publication:
    Caller-owned coefficient storage with revision identity.

Bound execution:
    Revision-bound feedback, forecast and prospective
    proposals.

## Numerical coordinates

The caller supplies normalized state, target and action
coordinates consistent with the published bank schema.

Normalization metadata is conserved with publication.
The prospective interface does not perform normalization.

## Execution boundaries

The caller provides a bounded state/action envelope and
maximum transition budget.

Requests cannot expand the published envelope.

A malformed or over-budget request does not publish an
output. A valid request with no admissible candidate
publishes an abstention.

## Temporal research

S3 event-assisted admission and Lazy32 incremental
estimation remain experimental references.

Their standalone production lifecycle, history ownership,
numerical range contract and actual TBCC integration
require separate qualification.
