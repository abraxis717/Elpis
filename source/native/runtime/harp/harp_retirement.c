#include "harp_retirement.h"

static int hrt_expected_residency(
    const hau_state *state,
    uint32_t *out
)
{
    if(!state || !out)
        return HRT_INVALID;

    if(ha_validate(&state->view)!=HA_OK)
        return HRT_STATE;

    const uint64_t rolling=
        state->view.end-state->view.oldest;

    const uint64_t slots=
        (uint64_t)state->view.pinned+rolling;

    const uint64_t pages=(slots+27u)/28u;

    if(pages>HRT_MAX_PHYSICAL)
        return HRT_RESIDENCY;

    *out=(uint32_t)pages;

    return HRT_OK;
}

int hrt_begin(
    const hau_state *state,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot,
    uint32_t resident_pages,
    hau_state *out
)
{
    if(!state || !current || !snapshot ||
       !out || out==state)
        return HRT_INVALID;

    int rc=hau_validate(
        state,current,physical_revision,snapshot
    );

    if(rc)
        return rc;

    uint32_t expected;

    rc=hrt_expected_residency(state,&expected);

    if(rc)
        return rc;

    if(resident_pages!=expected)
        return HRT_RESIDENCY;

    if(state->view.revision==UINT64_MAX)
        return HRT_EXHAUSTED;

    hau_state next=*state;

    ++next.view.revision;

    if(resident_pages==0) {
        hau_invalidate(&next);
    } else {
        next.reserved=HRT_RESERVED_RETIRING;
    }

    *out=next;

    return HRT_OK;
}

int hrt_prepare(
    const hau_state *state,
    uint64_t physical_revision,
    uint32_t resident_pages,
    uint32_t quantum,
    hrt_plan *out
)
{
    if(!state || !out ||
       !quantum || quantum>HRT_MAX_QUANTUM)
        return HRT_INVALID;

    if(state->active!=1 ||
       state->reserved!=HRT_RESERVED_RETIRING)
        return HRT_STATE;

    if(state->physical_revision!=physical_revision)
        return HRT_REVISION;

    uint32_t expected;

    int rc=hrt_expected_residency(
        state,&expected
    );

    if(rc)
        return rc;

    if(!resident_pages ||
       resident_pages>expected)
        return HRT_RESIDENCY;

    if(physical_revision==UINT64_MAX ||
       state->view.revision==UINT64_MAX)
        return HRT_EXHAUSTED;

    hrt_plan plan={0};

    plan.next=*state;

    plan.count=resident_pages<quantum
        ? resident_pages
        : quantum;

    plan.first=resident_pages-plan.count;
    plan.remaining=plan.first;
    plan.complete=plan.remaining==0;

    ++plan.next.physical_revision;
    ++plan.next.view.revision;

    if(plan.complete)
        hau_invalidate(&plan.next);

    *out=plan;

    return HRT_OK;
}
