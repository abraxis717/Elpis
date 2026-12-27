#include "hecs_bound.h"

#include <math.h>
#include <string.h>

static hecs_bound_status map_publication(
    hecs_pub_status rc)
{
    switch(rc){
    case HECS_PUB_OK:
        return HECS_BOUND_OK;

    case HECS_PUB_EMPTY:
        return HECS_BOUND_EMPTY;

    case HECS_PUB_OWNER:
    case HECS_PUB_SCHEMA:
    case HECS_PUB_STALE:
        return HECS_BOUND_REVISION;

    default:
        return HECS_BOUND_INVALID;
    }
}

hecs_bound_status hecs_bound_prepare(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    const hecs_id_limits *id_limits,
    hecs_bound_control *out)
{
    hecs_publication view;
    hecs_bound_control next;
    hecs_pub_status rc;

    if(!out || !id_limits)
        return HECS_BOUND_INVALID;

    rc=hecs_slot_view(
        slot,expected,&view
    );

    if(rc!=HECS_PUB_OK)
        return map_publication(rc);

    memset(&next,0,sizeof(next));

    next.identity=*expected;

    next.identification_status=
        hecs_identify_affine(
            &view.bank,
            id_limits,
            &next.identification
        );

    /*
     * Cache negative identification outcomes.
     * Do not repeat identification per decision.
     */
    *out=next;

    if(next.identification_status!=HECS_ID_OK)
        return HECS_BOUND_UNIDENTIFIED;

    return HECS_BOUND_OK;
}

hecs_bound_status hecs_bound_feedback(
    const hecs_bank_slot *slot,
    const hecs_bound_control *control,
    const hecs_state *state,
    const hecs_state *target,
    double rho,
    double *out)
{
    hecs_pub_status rc;
    hecs_status result;
    double action;

    if(!control || !state || !target || !out)
        return HECS_BOUND_INVALID;

    rc=hecs_revision_check(
        slot,&control->identity
    );

    if(rc!=HECS_PUB_OK)
        return map_publication(rc);

    if(!slot->identity.revision || !slot->count)
        return HECS_BOUND_EMPTY;

    if(control->identification_status!=HECS_ID_OK)
        return HECS_BOUND_UNIDENTIFIED;

    if(slot->family!=HECS_AFFINE)
        return HECS_BOUND_UNIDENTIFIED;

    if(!isfinite(rho) || rho<0 || rho>=1)
        return HECS_BOUND_INVALID;

    if(!isfinite(state->x[0]) ||
       !isfinite(state->x[1]) ||
       !isfinite(target->x[0]) ||
       !isfinite(target->x[1]))
        return HECS_BOUND_NUMERICAL;

    if(fabs(state->x[0])>slot->limits.state_limit ||
       fabs(state->x[1])>slot->limits.state_limit ||
       fabs(target->x[0])>slot->limits.state_limit ||
       fabs(target->x[1])>slot->limits.state_limit)
        return HECS_BOUND_NUMERICAL;

    result=hecs_feedback_compensated(
        &control->identification,
        state,target,rho,
        slot->limits.action_limit,
        &action
    );

    if(result!=HECS_OK)
        return HECS_BOUND_NUMERICAL;

    *out=action;

    return HECS_BOUND_OK;
}
