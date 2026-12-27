#include "hecs_admission.h"

#include <math.h>
#include <string.h>

void hecs_admission_init(hecs_admission *state)
{
    if(state)
        memset(state,0,sizeof(*state));
}

static int observe_gate(
    hecs_adm_gate *g,
    const hecs_adm_pending *p,
    double observed)
{
    double e[2];
    unsigned a;

    e[0]=fabs(p->baseline-observed);
    e[1]=fabs(p->candidate-observed);

    if(!isfinite(e[0]) || !isfinite(e[1]) ||
       g->matured==UINT64_MAX)
        return 0;

    for(a=0;a<2;a++){
        if(g->matured==0)
            g->loss[a]=e[a];
        else
            g->loss[a]+=
                (1./64.)*(e[a]-g->loss[a]);
    }

    g->matured++;

    return 1;
}

static void select_gate(hecs_adm_gate *g)
{
    unsigned next=g->active;

    if(g->matured<32){
        next=0;
    }else{
        double baseline=g->loss[0];
        double candidate=g->loss[1];

        if(baseline<=1e-12){
            next=0;
        }else if(!g->active){
            if(candidate<baseline*(1.-.05))
                next=1;
        }else{
            if(candidate>=baseline*(1.-0.))
                next=0;
        }
    }

    g->active=next;
}

static int observe_wake(
    hecs_adm_wake *w,
    double error)
{
    if(!isfinite(error) ||
       w->matured==UINT64_MAX)
        return 0;

    if(w->matured==0){
        w->fast=error;
        w->slow=error;
    }else{
        w->fast+=(error-w->fast)/8.;
        w->slow+=(error-w->slow)/64.;
    }

    w->matured++;

    if(w->matured>=64 &&
       w->slow>1e-12 &&
       w->fast>=2.*w->slow){
        if(w->streak<4)
            w->streak++;
    }else{
        w->streak=0;
    }

    return 1;
}

hecs_adm_status hecs_admission_begin(
    hecs_admission *state,
    uint64_t revision,
    uint64_t tick,
    double observed,
    hecs_adm_request *request)
{
    hecs_admission n;
    hecs_adm_request r;
    hecs_adm_pending *p;

    uint64_t age;
    unsigned event=0;
    unsigned i;

    if(!state || !request || revision==0 ||
       tick>UINT64_MAX-128u)
        return HECS_ADM_INVALID;

    if(!isfinite(observed))
        return HECS_ADM_NUMERICAL;

    if(state->initialized){
        if(revision<state->revision)
            return HECS_ADM_STALE;

        if(state->opened)
            return HECS_ADM_SEQUENCE;

        if(revision==state->revision &&
           tick!=state->tick+1u)
            return HECS_ADM_SEQUENCE;
    }

    n=*state;

    if(!n.initialized || revision!=n.revision){
        memset(&n,0,sizeof(n));

        n.initialized=1;
        n.revision=revision;
        n.origin=tick;
    }

    n.tick=tick;
    age=tick-n.origin;

    p=&n.pending[age%HECS_ADM_DELAY];

    if(age>=HECS_ADM_DELAY){
        if(!p->valid || p->target!=tick)
            return HECS_ADM_SEQUENCE;

        if(!observe_wake(
            &n.wake,fabs(p->baseline-observed)))
            return HECS_ADM_NUMERICAL;

        if(p->eligible &&
           !observe_gate(&n.gate,p,observed))
            return HECS_ADM_NUMERICAL;

        p->valid=0;
    }

    select_gate(&n.gate);

    if(age%HECS_ADM_REFRESH==0){
        unsigned scheduled=
            age%HECS_ADM_PERIOD<HECS_ADM_WINDOW;

        unsigned event_probe=
            tick<n.wake.probe_until;

        unsigned previous=n.enabled;

        if(!n.gate.active &&
           !scheduled &&
           !event_probe &&
           tick>=n.wake.next_event &&
           n.wake.streak>=4){

            if(n.wake.events==UINT64_MAX)
                return HECS_ADM_INVALID;

            n.wake.probe_until=
                tick+HECS_ADM_WINDOW;

            n.wake.next_event=
                n.wake.probe_until+
                HECS_ADM_COOLDOWN;

            n.wake.streak=0;
            n.wake.events++;

            event_probe=1;
            event=1;
        }

        n.enabled=
            n.gate.active ||
            scheduled ||
            event_probe;

        if(n.enabled&&!previous){
            n.run_age=0;

            memset(&n.gate,0,sizeof(n.gate));

            for(i=0;i<HECS_ADM_DELAY;i++)
                n.pending[i].eligible=0;
        }

        if(!n.enabled){
            n.refresh_valid=0;
            n.run_age=0;
        }
    }

    /*
     * Historical selection uses age >= 32.
     * Saturation avoids indefinite counter growth.
     */
    if(n.enabled && n.run_age<HECS_ADM_WARMUP)
        n.run_age++;

    n.refresh_requested=
        n.enabled &&
        age%HECS_ADM_REFRESH==0;

    n.opened=1;

    memset(&r,0,sizeof(r));

    r.revision=revision;
    r.tick=tick;
    r.enabled=n.enabled;
    r.refresh=n.refresh_requested;
    r.active=n.gate.active;
    r.event=event;

    *state=n;
    *request=r;

    return HECS_ADM_OK;
}

hecs_adm_status hecs_admission_finish(
    hecs_admission *state,
    uint64_t revision,
    uint64_t tick,
    double baseline,
    double candidate,
    unsigned candidate_valid,
    unsigned refresh_ok,
    hecs_adm_result *result)
{
    hecs_admission n;
    hecs_adm_result r;
    hecs_adm_pending *p;
    unsigned eligible,selected;

    if(!state || !result ||
       candidate_valid>1 ||
       refresh_ok>1)
        return HECS_ADM_INVALID;

    if(!state->initialized ||
       revision!=state->revision)
        return HECS_ADM_STALE;

    if(!state->opened || tick!=state->tick)
        return HECS_ADM_SEQUENCE;

    if(refresh_ok&&!state->refresh_requested)
        return HECS_ADM_INVALID;

    if(refresh_ok&&!candidate_valid)
        return HECS_ADM_INVALID;

    if(!isfinite(baseline) ||
       (candidate_valid&&!isfinite(candidate)))
        return HECS_ADM_NUMERICAL;

    n=*state;

    if(n.refresh_requested)
        n.refresh_valid=refresh_ok;

    /*
     * Missing or invalid candidate data revokes
     * the cache until another successful refresh.
     */
    if(!candidate_valid)
        n.refresh_valid=0;

    eligible=
        n.enabled &&
        n.refresh_valid &&
        candidate_valid;

    selected=
        eligible &&
        n.gate.active &&
        n.run_age>=HECS_ADM_WARMUP;

    p=&n.pending[
        (tick-n.origin)%HECS_ADM_DELAY];

    if(p->valid)
        return HECS_ADM_SEQUENCE;

    p->baseline=baseline;
    p->candidate=candidate_valid?
        candidate:baseline;

    p->target=tick+HECS_ADM_DELAY;
    p->valid=1;
    p->eligible=eligible;

    n.opened=0;

    memset(&r,0,sizeof(r));

    r.revision=revision;
    r.tick=tick;
    r.prediction=selected?candidate:baseline;
    r.selected=selected;
    r.eligible=eligible;

    *state=n;
    *result=r;

    return HECS_ADM_OK;
}
