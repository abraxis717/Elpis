#include "hecs_typed_admission.h"
#include <string.h>

static int valid_operation(uint32_t op, uint32_t mode)
{
    if(op == HECS_NATIVE_COMMIT ||
       (op == HECS_NATIVE_LOCAL_REFINEMENT || op==HECS_NATIVE_PROPAGATION))
        return mode == 0;
    if(op == HECS_NATIVE_MODE)
        return mode < HECS_FUNNEL_MODE_COUNT;
    return 0;
}

static int valid_state(const hecs_funnel_state *s)
{
    return s && s->revision != 0 && !s->busy &&
           s->mode < HECS_FUNNEL_MODE_COUNT;
}

static int same_coordinate(
    const hecs_native_coordinate *a,
    const hecs_native_coordinate *b)
{
    return memcmp(a->session,b->session,32)==0 &&
           a->instance==b->instance &&
           a->generation==b->generation &&
           memcmp(a->state_root,b->state_root,32)==0 &&
           a->store_instance==b->store_instance &&
           a->revision==b->revision;
}

static int valid_coordinate(
    const hecs_native_coordinate *c)
{
    return c->instance != 0 &&
           c->store_instance != 0;
}

static int valid_transaction(uint32_t op, uint64_t token)
{
    return op == HECS_NATIVE_COMMIT ?
           token != 0 : token == 0;
}

hecs_funnel_status hecs_native_observe(
    hecs_funnel_state *state,
    void *owner,
    hecs_native_sample_fn sample,
    uint32_t operation,
    uint32_t mode,
    hecs_native_request *out)
{
    hecs_native_request next;
    hecs_funnel_status rc = HECS_FUNNEL_INVALID;

    if(!valid_state(state) || !sample || !out ||
       !valid_operation(operation,mode))
        return HECS_FUNNEL_INVALID;

    memset(&next,0,sizeof(next));
    state->busy=1;

    if(sample(owner,&next.coordinate,&next.transaction)){
        rc=HECS_FUNNEL_OWNER_FAILED;
        goto release;
    }

    if(!valid_coordinate(&next.coordinate) ||
       !valid_transaction(operation,next.transaction))
        goto release;

    next.admission_revision=state->revision;
    next.operation=operation;
    next.mode=mode;

    *out=next;
    rc=HECS_FUNNEL_OK;

release:
    state->busy=0;
    return rc;
}

hecs_funnel_status hecs_native_admit(
    hecs_funnel_state *state,
    void *owner,
    hecs_native_sample_fn sample,
    hecs_native_apply_fn apply,
    const hecs_native_request *request)
{
    hecs_native_coordinate current;
    hecs_native_request candidate;
    uint64_t transaction=0;
    hecs_funnel_status rc=HECS_FUNNEL_INVALID;

    if(!valid_state(state) || !sample || !request)
        return HECS_FUNNEL_INVALID;

    candidate=*request;

    if(!valid_operation(candidate.operation,candidate.mode) ||
       !valid_transaction(candidate.operation,candidate.transaction))
        return HECS_FUNNEL_INVALID;

    if((candidate.operation==HECS_NATIVE_COMMIT ||
        (candidate.operation==HECS_NATIVE_LOCAL_REFINEMENT || candidate.operation==HECS_NATIVE_PROPAGATION))
       && !apply)
        return HECS_FUNNEL_INVALID;

    if(state->revision==UINT64_MAX)
        return HECS_FUNNEL_EXHAUSTED;

    state->busy=1;

    memset(&current,0,sizeof(current));

    if(sample(owner,&current,&transaction)){
        rc=HECS_FUNNEL_OWNER_FAILED;
        goto release;
    }

    if(!valid_coordinate(&current) ||
       candidate.admission_revision!=state->revision ||
       candidate.transaction!=transaction ||
       !same_coordinate(&candidate.coordinate,&current)){
        rc=HECS_FUNNEL_STALE;
        goto release;
    }

    if(candidate.operation==HECS_NATIVE_COMMIT ||
       (candidate.operation==HECS_NATIVE_LOCAL_REFINEMENT || candidate.operation==HECS_NATIVE_PROPAGATION)){
        if(apply(owner,&candidate)){
            rc=HECS_FUNNEL_OWNER_FAILED;
            goto release;
        }
    }else{
        state->mode=candidate.mode;
    }

    state->revision++;
    rc=HECS_FUNNEL_OK;

release:
    state->busy=0;
    return rc;
}
