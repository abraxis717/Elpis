#include "hecs_funnel.h"

#include <string.h>
#include <stdint.h>
#include <math.h>

static int same_revision(const hecs_revision *a, const hecs_revision *b)
{
    return a->owner==b->owner && a->schema==b->schema &&
           a->incarnation==b->incarnation && a->revision==b->revision;
}

static int same_envelope(const hecs_funnel_envelope *a,
                         const hecs_funnel_envelope *b)
{
    return same_revision(&a->key.bank,&b->key.bank) &&
           a->key.observation==b->key.observation &&
           a->key.objective==b->key.objective &&
           a->coefficients==b->coefficients &&
           a->harness==b->harness && a->funnel==b->funnel;
}

void hecs_funnel_init(hecs_funnel_state *state)
{
    if(state){
        state->revision=1u;
        state->mode=HECS_FUNNEL_HOLD;
        state->busy=0u;
    }
}

hecs_funnel_status hecs_funnel_observe(
    const hecs_funnel_state *state,
    const hecs_bank_slot *slot,
    void *owner,
    hecs_funnel_sample_fn sample,
    hecs_funnel_envelope *out)
{
    hecs_funnel_envelope next;
    if(!state || !slot || !sample || !out ||
       state->revision==0 || state->busy ||
       state->mode>=HECS_FUNNEL_MODE_COUNT)
        return HECS_FUNNEL_INVALID;
    memset(&next,0,sizeof(next));
    if(sample(owner,&next))
        return HECS_FUNNEL_OWNER_FAILED;
    if(next.key.observation==0 || next.key.objective==0 ||
       next.coefficients==0 || next.harness==0 ||
       !same_revision(&next.key.bank,&slot->identity) ||
       hecs_revision_check(slot,&next.key.bank)!=HECS_PUB_OK)
        return HECS_FUNNEL_STALE;
    next.funnel=state->revision; /* never trusted from callback */
    *out=next;
    return HECS_FUNNEL_OK;
}

hecs_funnel_status hecs_funnel_admit(
    hecs_funnel_state *state,
    hecs_bank_slot *slot,
    void *owner,
    hecs_funnel_sample_fn sample,
    hecs_funnel_apply_fn apply,
    const hecs_funnel_request *request,
    hecs_funnel_state *out)
{
    hecs_funnel_envelope now;
    hecs_funnel_state next;
    hecs_funnel_status rc;
    hecs_revision published;
    hecs_pub_status ps;
    hecs_status hs;

    if(!state || !slot || !request || !sample || !out ||
       state->revision==0 || state->busy ||
       state->mode>=HECS_FUNNEL_MODE_COUNT ||
       request->kind<HECS_FUNNEL_MODE_REQUEST ||
       request->kind>HECS_FUNNEL_BANK_REQUEST)
        return HECS_FUNNEL_INVALID;
    if(state->revision==UINT64_MAX)
        return HECS_FUNNEL_EXHAUSTED;
    if(request->kind==HECS_FUNNEL_MODE_REQUEST &&
       request->mode>=HECS_FUNNEL_MODE_COUNT)
        return HECS_FUNNEL_INVALID;
    if(request->kind==HECS_FUNNEL_ACTION_REQUEST &&
       (!request->proposal || !apply))
        return HECS_FUNNEL_INVALID;
    if(request->kind==HECS_FUNNEL_BANK_REQUEST && !request->bank)
        return HECS_FUNNEL_INVALID;

    /* The read and authoritative write occur in this one non-yielding call.
     * It assumes all writers share the SAME owner serialization domain.
     */
    rc=hecs_funnel_observe(state,slot,owner,sample,&now);
    if(rc!=HECS_FUNNEL_OK)
        return rc;
    if(!same_envelope(&now,&request->observed))
        return HECS_FUNNEL_STALE;

    next=*state;
    if(request->kind==HECS_FUNNEL_ACTION_REQUEST){
        hs=hecs_proposal_check(slot,&now.key,request->proposal);
        if(hs!=HECS_OK || request->proposal->result.selected>=HECS_MAX_CANDIDATES ||
           fabs(request->proposal->result.action)>slot->limits.action_limit)
            return HECS_FUNNEL_REJECTED;
        /* Protect against synchronous reentry while external owner applies. */
        state->busy=1u;
        hs=apply(owner,request->proposal->result.action)==0 ? HECS_OK:HECS_INVALID;
        state->busy=0u;
        if(hs!=HECS_OK)
            return HECS_FUNNEL_OWNER_FAILED;
    }else if(request->kind==HECS_FUNNEL_BANK_REQUEST){
        ps=hecs_slot_publish(slot,&now.key.bank,request->bank,&published);
        if(ps!=HECS_PUB_OK)
            return HECS_FUNNEL_REJECTED;
    }else{
        next.mode=request->mode;
    }

    next.revision++;
    *state=next;
    *out=next;
    return HECS_FUNNEL_OK;
}
