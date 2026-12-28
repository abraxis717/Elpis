#include "nanogpt_native.h"

#include <math.h>
#include <string.h>

static int observation_valid(
    const ct_governor_observation *o)
{
    unsigned i;

    if(!o||
       o->abi!=CT_GOVERNOR_ABI||
       o->reserved||
       !o->admission_revision||
       !o->coordinate.session.instance||
       !o->coordinate.store_instance||
       o->mode>=HECS_FUNNEL_MODE_COUNT||
       o->turn_open>1u||
       o->poisoned>1u||
       !(o->eligible_modes&CT_GOVERNOR_MODE_HOLD)||
       (o->eligible_modes&~15u))
        return 0;

    if(o->transaction&&!o->turn_open)
        return 0;

    if(o->poisoned&&!o->transaction)
        return 0;

    if(!o->turn_open){
        for(i=0;i<12u;i++){
            if(o->remaining[i])
                return 0;
        }
    }

    if((o->turn_open||
        o->transaction||
        o->poisoned||
        o->admission_revision==UINT64_MAX)&&
       o->eligible_modes!=CT_GOVERNOR_MODE_HOLD)
        return 0;

    return 1;
}

int ngpt_native_encode(
    const ct_governor_observation *o,
    uint8_t out[NGPT_NATIVE_TOKENS])
{
    uint8_t next[NGPT_NATIVE_TOKENS];
    unsigned i;

    if(!out||!observation_valid(o))
        return NGPT_INVALID;

    /*
     * Fixed vocabulary and fixed context length.
     * Budget tokens occupy fixed dimension positions.
     * 2 means no available reservation in that dimension.
     */
    next[0]=1u;
    next[1]=(uint8_t)(4u+o->mode);
    next[2]=(uint8_t)(8u+o->turn_open);
    next[3]=(uint8_t)(10u+(o->transaction!=0));

    for(i=0;i<12u;i++){
        next[4u+i]=o->remaining[i]?
            (uint8_t)(32u+i):2u;
    }

    /*
     * The initial policy admits inference only when
     * an actionable between-turn decision exists.
     *
     * Health, eligibility and revision exhaustion
     * are checked mechanically before inference.
     */
    memcpy(out,next,sizeof next);

    return NGPT_OK;
}

int ngpt_native_propose(
    const ngpt_governor *governor,
    const ct_governor_observation *observed,
    ngpt_scratch *scratch,
    ngpt_native_proposal *out)
{
    uint8_t tokens[NGPT_NATIVE_TOKENS];
    ngpt_native_proposal next;
    ngpt_decision decision;
    int rc;

    if(!governor||!observed||!scratch||!out)
        return NGPT_INVALID;

    if(!governor->qualified)
        return NGPT_UNQUALIFIED;

    if(!governor->weights||
       !isfinite(governor->min_margin)||
       governor->min_margin<0.f)
        return NGPT_INVALID;

    rc=ngpt_native_encode(observed,tokens);
    if(rc!=NGPT_OK)return rc;

    /*
     * Do not expend inference work when the owner
     * cannot admit any non-HOLD mode.
     */
    if(observed->turn_open||
       observed->transaction||
       observed->poisoned||
       observed->admission_revision==UINT64_MAX||
       observed->eligible_modes==
           CT_GOVERNOR_MODE_HOLD)
        return NGPT_ABSTAIN;

    rc=ngpt_infer(
        governor->weights,
        tokens,
        NGPT_NATIVE_TOKENS,
        scratch,
        &decision
    );

    if(rc!=NGPT_OK)return rc;

    if(!isfinite(decision.margin))
        return NGPT_NONFINITE;

    if(decision.mode>=HECS_FUNNEL_MODE_COUNT)
        return NGPT_INVALID;

    if(decision.mode==HECS_FUNNEL_HOLD||
       decision.margin<=0.f||
       decision.margin<governor->min_margin||
       !(observed->eligible_modes&
         (1u<<decision.mode))||
       decision.mode==observed->mode)
        return NGPT_ABSTAIN;

    memset(&next,0,sizeof next);

    next.observed=*observed;
    next.margin=decision.margin;
    next.mode=decision.mode;
    next.abi=NGPT_NATIVE_ABI;

    *out=next;

    return NGPT_OK;
}
