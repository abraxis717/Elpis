#ifndef ELPIS_HARP_AUTHORITY_H
#define ELPIS_HARP_AUTHORITY_H

#include <stdint.h>
#include "elpis/ecs_c_enrollment.h"
#include "harp_address.h"

/*
 * Internal owner-bound HARP state.
 *
 * The enclosing production coordinator must supply
 * authenticated coordinates and directory revisions.
 *
 * Neither this structure nor its snapshots constitute
 * independently valid execution credentials.
 */

enum {
    HAU_OK=0,
    HAU_INVALID=750,
    HAU_INACTIVE=751,
    HAU_FOREIGN=752,
    HAU_SESSION=753,
    HAU_EVIDENCE_STALE=754,
    HAU_LOGICAL_STALE=755,
    HAU_PHYSICAL_STALE=756,
    HAU_EXHAUSTED=757,
    HAU_STATE=758
};

typedef struct {
    ha_view view;
    eve_coordinate coordinate;
    uint64_t physical_revision;
    uint32_t active;
    uint32_t reserved;
} hau_state;

typedef struct {
    eve_coordinate coordinate;
    uint64_t logical_revision;
    uint64_t physical_revision;
} hau_snapshot;

/*
 * Construct an initial state from authoritative owner
 * inputs. Does not publish or initialize physical pages.
 *
 * Caller must establish backing residency separately.
 *
 * Storage must be zero-initialized before first use.
 * Reinitialization requires prior invalidation.
 * The retained owner and revision watermark must
 * never be reset during the enclosing owner's life.
 */
int hau_initialize(
    hau_state *,
    const eve_coordinate *,
    uint64_t physical_revision,
    uint32_t pinned,
    uint32_t rolling,
    uint64_t oldest,
    uint64_t end
);

/*
 * Sample an already initialized, current state.
 * All output is conserved on refusal.
 */
int hau_sample(
    const hau_state *,
    const eve_coordinate *,
    uint64_t physical_revision,
    hau_snapshot *
);

/*
 * Validate a borrowed snapshot against authoritative
 * current state. Never trust snapshot fields alone.
 */
int hau_validate(
    const hau_state *,
    const eve_coordinate *,
    uint64_t physical_revision,
    const hau_snapshot *
);

/*
 * Prepare a prospective state before publication.
 * This function has no physical side effects.
 *
 * Only the enclosing owner may install the prepared
 * state, after successful physical publication.
 */
int hau_prepare_append(
    const hau_state *,
    const eve_coordinate *,
    uint64_t physical_revision,
    const hau_snapshot *,
    uint32_t pages,
    hau_state *
);

/*
 * Invalidate the local descriptor.
 * Physical retirement remains owner responsibility.
 *
 * Retains the owner and monotonic logical revision
 * watermark while clearing active authority.
 *
 * The enclosing owner must conserve this watermark
 * until its own destruction.
 */
/*
 * Prepare a one-way prefix seal without changing
 * physical residency or publishing any payload.
 *
 * The enclosing owner must install the result only
 * after authenticating the current coordinate and
 * admitting the transition through its ledger.
 */
int hau_prepare_seal(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot,
    uint32_t pinned,
    hau_state *out);

void hau_invalidate(hau_state *);

/*
 * Internal owner-only synchronization.
 * Never call with an unauthenticated coordinate.
 */
int hau_synchronize(
    hau_state *,
    const eve_coordinate *,
    uint64_t physical_revision
);

#endif
