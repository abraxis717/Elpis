# Furyan native R1

## Authority

The historical R0 oracle was recovered, but its original
normalization module and formal specification were unavailable.

R1 preserves the observable placement predicates of that oracle.
R1 does not claim exact R0 normalization, certificate digest,
lexicographic selection or serialized result parity.

## Domain

Operations are dense indices in a caller-supplied finite problem.
There are nine logical ranks, 0 through 8 inclusive.

Every operation occupies its own lane at its assigned rank.

PRECEDES(a,b):
    rank(b) >= rank(a) + 1

ROUTE(a,b):
    rank(b) >= rank(a) + 2
    one intermediate locus in lane b

MEMORY(a,b):
    rank(b) >= rank(a) + 2
    one intermediate locus in lane a

Intermediate loci must be strictly between the two ranks.

A tail requires one ROUTE or MEMORY locus in its declared lane,
strictly after its referenced operation, through rank 8.

All loci must be injective within each lane.
No locus may occupy the operation's own rank.

## R1-specific representation

Edge and tail identities are their ordered array indices.
Repeated constraints are distinct demands, not silently deduplicated.

Witness order is non-PRECEDES edge order followed by tail order.
This is not the historical string-based R0 witness ordering.

Empty problems are valid.
Self-edges and cycles are structurally valid but cannot satisfy
their positive separation constraints.

Capacities:
- 60 operations
- 480 edges
- 480 tails
- 480 total locus demands

These are R1 implementation limits, not recovered R0 limits.

## Verification

FL_OK establishes that the supplied witness satisfies the supplied
problem. It grants no mutation, reservation or execution authority.

FL_BAD_WITNESS means that the supplied witness is invalid.
It does not establish that the problem is unsatisfiable.

FL_INVALID and FL_CAPACITY identify malformed or unsupported inputs.

FL_UNSAT and FL_INDETERMINATE are reserved for the future resolver.

No raw C struct bytes constitute a stable wire format or digest.
Revision-bound certificates and canonical serialization are deferred
to the integration tranche.

## Ownership

Both inputs are borrowed, read-only and caller-owned.
The verifier has fixed automatic workspace and no heap allocation.
It retains no state between calls.

No physical port mapping, geometry ownership, persistent state,
or mandatory global rank barrier is introduced.

## Bounded resolution

The resolver enumerates operation ranks in ascending operation
index and ascending rank order.

Positive-gap interval propagation may eliminate impossible
rank assignments without changing the feasible set.

For each complete rank assignment, demands are partitioned by
lane. Exact bipartite matching determines whether the remaining
demands can occupy distinct permitted ranks.

The first feasible rank assignment is selected. Within that
assignment, each demand receives the smallest rank that
preserves feasibility of the remaining demands.

The resulting certificate is independently verified.

Fuel units are deterministic logical work charges, not CPU
cycles or wall-clock time. Structural validation, fixed-size
workspace initialization and statistics publication have
separate fixed-capacity costs.

Metered search includes rank nodes, propagation passes,
constraint visits, demand construction, lane visits, matching
rank probes, augmenting-path updates and final verification.

FL_UNSAT requires complete finite infeasibility proof.
FL_INDETERMINATE reports fuel exhaustion.
Neither publishes a partial certificate.

No persistent cache, recursive search stack, heap allocation,
or execution authority is introduced.
