#ifndef ELPIS_HARP_RETIREMENT_HEADROOM_H
#define ELPIS_HARP_RETIREMENT_HEADROOM_H

#include "harp_retirement.h"

/*
 * Reserve worst-case revision headroom for:
 *
 *   logical: begin + one step per page + reactivation
 *   physical: one publication per page
 *
 * No reservation ledger or persistent field is added.
 * The retirement state excludes competing mutations.
 */
static inline int hrt_headroom(
    uint64_t logical_revision,
    uint64_t physical_revision,
    uint32_t resident_pages
)
{
    if(resident_pages>HRT_MAX_PHYSICAL)
        return HRT_RESIDENCY;

    const uint64_t logical_required=
        (uint64_t)resident_pages+2u;

    const uint64_t physical_required=
        resident_pages;

    if(UINT64_MAX-logical_revision<
       logical_required)
        return HRT_EXHAUSTED;

    if(UINT64_MAX-physical_revision<
       physical_required)
        return HRT_EXHAUSTED;

    return HRT_OK;
}

#endif
