#ifndef ELPIS_HECS_FUNNEL_H
#define ELPIS_HECS_FUNNEL_H

/* Native admission funnel. C99, no heap, no locks, caller-owned state.
 * This is a new adapter, not an alteration of the existing H_ECS ABI.
 * Every *authoritative* writer must enter via this funnel for the
 * serialized-owner invariant to hold. No concurrent access is permitted.
 */
#include "hecs_prospect.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HECS_FUNNEL_ABI 1u
#define HECS_FUNNEL_MODE_COUNT 4u

typedef enum {
    HECS_FUNNEL_HOLD=0,
    HECS_FUNNEL_OBSERVE=1,
    HECS_FUNNEL_REFINE=2,
    HECS_FUNNEL_CONSERVE=3
} hecs_funnel_mode;

typedef enum {
    HECS_FUNNEL_MODE_REQUEST=1,
    HECS_FUNNEL_ACTION_REQUEST=2,
    HECS_FUNNEL_BANK_REQUEST=3
} hecs_funnel_kind;

typedef enum {
    HECS_FUNNEL_OK=0,
    HECS_FUNNEL_INVALID=1,
    HECS_FUNNEL_STALE=2,
    HECS_FUNNEL_REJECTED=3,
    HECS_FUNNEL_EXHAUSTED=4,
    HECS_FUNNEL_OWNER_FAILED=5
} hecs_funnel_status;

/* The external owner must provide current revision identities from its
 * actual mutable state, not from the candidate's cached observation.
 * 'coefficients' is specifically the CGC/core coefficient lineage,
 * independent of the H_ECS published bank revision.
 */
typedef struct {
    hecs_prospect_key key;
    uint64_t coefficients;
    uint64_t harness;
    uint64_t funnel;
} hecs_funnel_envelope;

typedef struct {
    uint64_t revision;
    unsigned mode;
    unsigned busy;  /* prevents synchronous callback reentry */
} hecs_funnel_state;

typedef struct {
    hecs_funnel_kind kind;
    hecs_funnel_envelope observed;
    unsigned mode;                /* MODE_REQUEST */
    const hecs_proposal *proposal; /* ACTION_REQUEST */
    const hecs_publication *bank;  /* BANK_REQUEST */
} hecs_funnel_request;

/* Returns 0 with current revisions, nonzero on failure. Serialized owner
 * must keep these revisions stable through admission and the write.
 */
typedef int (*hecs_funnel_sample_fn)(void *owner,
                                    hecs_funnel_envelope *out);
/* Must be a synchronous, preflighted all-or-nothing write. 0=accepted.
 * Never yield/reenter, retain request pointers, or publish independently.
 */
typedef int (*hecs_funnel_apply_fn)(void *owner, double action);

void hecs_funnel_init(hecs_funnel_state *state);

/* Snapshot under the caller's single-owner serialization domain.
 * The bank slot's true revision is checked independently of sample().
 * No publication/CGC mutation is allowed before admit().
 */
hecs_funnel_status hecs_funnel_observe(
    const hecs_funnel_state *state,
    const hecs_bank_slot *slot,
    void *owner,
    hecs_funnel_sample_fn sample,
    hecs_funnel_envelope *out);

/* Sole controlled mutation entry point. All fallible checks occur before
 * write; callback cannot roll back a partially applied external action.
 * Explicit serial owner is required; this function is NOT thread safe.
 * Output state is unchanged on failure.
 */
hecs_funnel_status hecs_funnel_admit(
    hecs_funnel_state *state,
    hecs_bank_slot *slot,
    void *owner,
    hecs_funnel_sample_fn sample,
    hecs_funnel_apply_fn apply,
    const hecs_funnel_request *request,
    hecs_funnel_state *out);

#ifdef __cplusplus
}
#endif

#endif
