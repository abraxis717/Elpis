#ifndef ELPIS_HARP_RETIREMENT_H
#define ELPIS_HARP_RETIREMENT_H

#include <stdint.h>
#include "harp_authority.h"

enum {
    HRT_MAX_PHYSICAL=9766,
    HRT_MAX_QUANTUM=256,
    HRT_RESERVED_RETIRING=1,

    HRT_OK=0,
    HRT_INVALID=800,
    HRT_STATE=801,
    HRT_REVISION=802,
    HRT_RESIDENCY=803,
    HRT_EXHAUSTED=804
};

/*
 * Compact prospective plan.
 *
 * Physical changes are represented by a contiguous
 * suffix interval rather than a persistent list.
 */
typedef struct {
    hau_state next;
    uint32_t first;
    uint32_t count;
    uint32_t remaining;
    uint32_t complete;
} hrt_plan;

/*
 * Prepare entry into retirement.
 *
 * Authentication uses the existing authority.
 * No live state or physical storage is modified.
 */
int hrt_begin(
    const hau_state *state,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot,
    uint32_t resident_pages,
    hau_state *out
);

/*
 * Prepare one descending physical suffix.
 *
 * Caller must authenticate the current owner/session
 * and enforce serialized execution.
 *
 * The prospective state may be published only after
 * the corresponding physical transaction succeeds.
 */
int hrt_prepare(
    const hau_state *state,
    uint64_t physical_revision,
    uint32_t resident_pages,
    uint32_t quantum,
    hrt_plan *out
);

#endif
