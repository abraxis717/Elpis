#ifndef ELPIS_HECS_PROSPECT_H
#define ELPIS_HECS_PROSPECT_H

#include "hecs.h"
#include "hecs_compact.h"
#include "hecs_publish.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Caller-serialized interface.
 *
 * The caller owns all observations, objectives,
 * action arrays and revision identities.
 *
 * Observation and objective revisions must be
 * nonzero and must not be reused within the
 * lifetime of their corresponding owner.
 *
 * No concurrent publication or mutation is
 * permitted during evaluation or validation.
 *
 * All output objects must be disjoint from
 * inputs and bank storage.
 *
 * State and target coordinates are normalized
 * according to the published bank's schema.
 *
 * Proposals are advisory, not execution rights.
 */

typedef struct {
    hecs_revision bank;
    uint64_t observation;
    uint64_t objective;
} hecs_prospect_key;

typedef struct {
    hecs_prospect_key key;
    hecs_state initial;
    hecs_objective objective;
    hecs_limits limits;
} hecs_prospect_request;

typedef struct {
    hecs_prospect_key key;
    hecs_status status;
    hecs_result result;
} hecs_proposal;

typedef struct {
    hecs_revision bank;
    uint64_t observation;
    hecs_state state;
} hecs_forecast_result;

/*
 * Output conservation:
 *
 * Forecast publishes only on HECS_OK.
 *
 * Planning publishes on HECS_OK or
 * HECS_ABSTAIN. All other statuses leave
 * the output object unchanged.
 */

hecs_status hecs_prospect_forecast(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    uint64_t observation,
    const hecs_state *initial,
    double action,
    const hecs_limits *limits,
    hecs_forecast_result *out
);

hecs_status hecs_prospect_dense(
    const hecs_bank_slot *slot,
    const hecs_prospect_request *request,
    const hecs_plan *plan,
    hecs_proposal *out
);

hecs_status hecs_prospect_compact(
    const hecs_bank_slot *slot,
    const hecs_prospect_request *request,
    const hecs_compact_plan *plan,
    hecs_proposal *out
);

/*
 * Checks freshness and successful selection.
 *
 * This does not authenticate a proposal or
 * reserve execution rights. The caller must
 * serialize validation with its own admission
 * and state mutation.
 */

hecs_status hecs_proposal_check(
    const hecs_bank_slot *slot,
    const hecs_prospect_key *current,
    const hecs_proposal *proposal
);

#ifdef __cplusplus
}
#endif

#endif
