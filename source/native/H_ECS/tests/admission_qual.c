#include "hecs_admission.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TICKS 8192u
#define WORLDS 8u
#define SEEDS 32u

static uint64_t checks;
static uint64_t rng;

static void require(int ok,const char *label)
{
    checks++;

    if(!ok){
        fprintf(stderr,
            "FAILED=%s CHECK=%llu\n",
            label,(unsigned long long)checks);

        exit(1);
    }
}

static double random_unit(void)
{
    uint64_t z;

    rng+=UINT64_C(0x9e3779b97f4a7c15);
    z=rng;

    z=(z^(z>>30))*
        UINT64_C(0xbf58476d1ce4e5b9);

    z=(z^(z>>27))*
        UINT64_C(0x94d049bb133111eb);

    return (double)((z^(z>>31))>>11)/
        9007199254740992.0;
}

/*
 * Independent historical S3 representation.
 * No calls into the native admission mechanism.
 */
typedef struct {
    double baseline,candidate;
    unsigned eligible;
} ref_pending;

typedef struct {
    ref_pending pending[6];

    double loss[2];
    double fast,slow;

    unsigned matured;
    unsigned wake_matured;
    unsigned streak;
    unsigned probe_until;
    unsigned next_event;
    unsigned events;

    unsigned active;
    unsigned enabled;
    unsigned run_age;
    unsigned refresh_valid;
} reference;

static unsigned reference_begin(
    reference *r,unsigned t,double observed)
{
    unsigned a;
    unsigned event=0;

    if(t>=6){
        ref_pending *p=&r->pending[t%6];

        double error=fabs(
            p->baseline-observed);

        if(r->wake_matured==0){
            r->fast=error;
            r->slow=error;
        }else{
            r->fast+=(error-r->fast)/8.;
            r->slow+=(error-r->slow)/64.;
        }

        r->wake_matured++;

        if(r->wake_matured>=64 &&
           r->slow>1e-12 &&
           r->fast>=2.*r->slow){

            if(r->streak<4)
                r->streak++;
        }else{
            r->streak=0;
        }

        if(p->eligible){
            double e[2];

            e[0]=fabs(p->baseline-observed);
            e[1]=fabs(p->candidate-observed);

            for(a=0;a<2;a++){
                if(r->matured==0)
                    r->loss[a]=e[a];
                else
                    r->loss[a]+=
                        (1./64.)*
                        (e[a]-r->loss[a]);
            }

            r->matured++;
        }
    }

    if(r->matured<32 ||
       r->loss[0]<=1e-12){
        r->active=0;
    }else if(!r->active){
        if(r->loss[1]<r->loss[0]*(1.-.05))
            r->active=1;
    }else{
        if(r->loss[1]>=r->loss[0])
            r->active=0;
    }

    if(t%8==0){
        unsigned scheduled=t%256<64;
        unsigned probing=t<r->probe_until;
        unsigned previous=r->enabled;

        if(!r->active &&
           !scheduled &&
           !probing &&
           t>=r->next_event &&
           r->streak>=4){

            r->probe_until=t+64;
            r->next_event=r->probe_until+64;
            r->streak=0;
            r->events++;

            probing=1;
            event=1;
        }

        r->enabled=
            r->active || scheduled || probing;

        if(r->enabled&&!previous){
            r->run_age=0;
            r->loss[0]=0.;
            r->loss[1]=0.;
            r->matured=0;
            r->active=0;

            for(a=0;a<6;a++)
                r->pending[a].eligible=0;
        }

        if(!r->enabled){
            r->refresh_valid=0;
            r->run_age=0;
        }
    }

    if(r->enabled)
        r->run_age++;

    return event;
}

static unsigned reference_finish(
    reference *r,unsigned t,
    double baseline,double candidate,
    unsigned refresh_ok)
{
    unsigned selected;

    if(r->enabled&&t%8==0)
        r->refresh_valid=refresh_ok;

    selected=
        r->enabled &&
        r->refresh_valid &&
        r->active &&
        r->run_age>=32;

    r->pending[t%6].baseline=baseline;
    r->pending[t%6].candidate=candidate;

    r->pending[t%6].eligible=
        r->enabled&&r->refresh_valid;

    return selected;
}

int main(void)
{
    uint64_t requests=0;
    uint64_t refreshes=0;
    uint64_t dormant=0;
    uint64_t selected=0;
    uint64_t events=0;
    uint64_t refusals=0;

    unsigned w,s,t;

    for(w=0;w<WORLDS;w++){
        for(s=0;s<SEEDS;s++){
            hecs_admission state;
            reference ref={0};

            const uint64_t origin=
                UINT64_C(10000000000);

            hecs_admission_init(&state);

            rng=UINT64_C(271810001)+
                w*UINT64_C(1000033)+
                s*UINT64_C(7919);

            for(t=0;t<TICKS;t++){
                hecs_adm_request req;
                hecs_adm_result res;

                double baseline,candidate;
                double observed=0.;
                double noise=random_unit();

                unsigned ref_event;
                unsigned ref_selected;
                unsigned ok;

                switch(w){
                case 0:
                    baseline=1.+noise;
                    candidate=.2*baseline;
                    break;
                case 1:
                    baseline=1.+noise;
                    candidate=2.*baseline;
                    break;
                case 2:
                    baseline=1.+noise;
                    candidate=(t/512%2)?
                        .2*baseline:2.*baseline;
                    break;
                case 3:
                    baseline=(t%512>=160 &&
                              t%512<192)?
                        20.+noise:.1+noise*.01;

                    candidate=2.*baseline;
                    break;
                case 4:
                    baseline=0.;
                    candidate=0.;
                    break;
                case 5:
                    baseline=1.+noise;
                    candidate=.95*baseline;
                    break;
                case 6:
                    baseline=1.+noise;
                    candidate=.1*baseline;
                    break;
                default:
                    baseline=1.+noise;
                    candidate=2.*random_unit();
                    break;
                }

                ref_event=reference_begin(
                    &ref,t,observed);

                require(
                    hecs_admission_begin(
                        &state,1,origin+t,
                        observed,&req)==HECS_ADM_OK,
                    "begin");

                require(
                    req.enabled==ref.enabled,
                    "enabled_parity");

                require(
                    req.refresh==
                        (ref.enabled&&t%8==0),
                    "refresh_parity");

                require(req.event==ref_event,
                    "event_parity");

                require(req.active==ref.active,
                    "active_parity");

                require(
                    state.gate.matured==ref.matured,
                    "maturation_parity");

                require(
                    state.gate.loss[0]==ref.loss[0] &&
                    state.gate.loss[1]==ref.loss[1],
                    "loss_parity");

                require(
                    state.wake.fast==ref.fast &&
                    state.wake.slow==ref.slow,
                    "wake_parity");

                ok=req.refresh &&
                    !(w==6&&t%40==0);

                if(req.refresh&&!ok)
                    refusals++;

                ref_selected=reference_finish(
                    &ref,t,baseline,candidate,ok);

                require(
                    hecs_admission_finish(
                        &state,1,origin+t,
                        baseline,candidate,1,ok,
                        &res)==HECS_ADM_OK,
                    "finish");

                require(
                    res.selected==ref_selected,
                    "selection_parity");

                require(
                    res.prediction==
                        (ref_selected?
                            candidate:baseline),
                    "prediction_parity");

                require(
                    res.eligible==
                        (ref.enabled&&
                            ref.refresh_valid),
                    "eligibility_parity");

                require(
                    !res.selected||req.enabled,
                    "dormant_selection");

                require(
                    !req.refresh||req.enabled,
                    "dormant_refresh");

                requests++;
                refreshes+=req.refresh;
                dormant+=!req.enabled;
                selected+=res.selected;
                events+=req.event;
            }

            require(
                state.wake.events==ref.events,
                "event_accounting");

            require(
                ref.events<=TICKS/128+1,
                "event_budget");

            if(w==0)
                require(ref.active,
                    "beneficial_admission");

            if(w==1||w==4)
                require(!ref.active,
                    "baseline_retention");

            if(w==3)
                require(ref.events>0,
                    "event_wake");
        }
    }

    puts("S3_POLICY_REPLAY=PASS");

    /*
     * Boundary tests: byte-level conservation.
     */
    {
        hecs_admission state,before;
        hecs_adm_request req,req_before;
        hecs_adm_result res,res_before;

        hecs_admission_init(&state);

        require(
            hecs_admission_begin(
                &state,1,100,0.,&req)
                ==HECS_ADM_OK,
            "initial_begin");

        before=state;
        req_before=req;

        require(
            hecs_admission_begin(
                &state,1,101,0.,&req)
                ==HECS_ADM_SEQUENCE,
            "double_begin");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&req,&req_before,
                sizeof(req))==0,
            "double_begin_conservation");

        memset(&res,0xA5,sizeof(res));
        memcpy(&res_before,&res,sizeof(res));

        require(
            hecs_admission_finish(
                &state,1,100,NAN,0.,1,1,&res)
                ==HECS_ADM_NUMERICAL,
            "nonfinite_baseline");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&res,&res_before,
                sizeof(res))==0,
            "nonfinite_conservation");

        require(
            hecs_admission_finish(
                &state,1,100,1.,0.,1,1,&res)
                ==HECS_ADM_OK,
            "finish_recovery");

        before=state;
        res_before=res;

        require(
            hecs_admission_finish(
                &state,1,100,1.,0.,1,1,&res)
                ==HECS_ADM_SEQUENCE,
            "duplicate_finish");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&res,&res_before,
                sizeof(res))==0,
            "duplicate_finish_conservation");

        req_before=req;

        require(
            hecs_admission_begin(
                &state,1,102,0.,&req)
                ==HECS_ADM_SEQUENCE,
            "skipped_tick");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&req,&req_before,
                sizeof(req))==0,
            "skipped_tick_conservation");

        require(
            hecs_admission_begin(
                &state,2,900,0.,&req)
                ==HECS_ADM_OK,
            "revision_reset");

        require(
            state.gate.matured==0 &&
            state.wake.matured==0 &&
            state.origin==900 &&
            req.refresh,
            "revision_reset_state");

        require(
            hecs_admission_finish(
                &state,2,900,1.,NAN,0,0,&res)
                ==HECS_ADM_OK,
            "missing_candidate");

        require(
            !res.selected &&
            !res.eligible &&
            res.prediction==1.,
            "missing_candidate_fallback");

        before=state;
        req_before=req;

        require(
            hecs_admission_begin(
                &state,1,901,0.,&req)
                ==HECS_ADM_STALE,
            "stale_revision");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&req,&req_before,
                sizeof(req))==0,
            "stale_revision_conservation");

        require(
            hecs_admission_begin(
                &state,2,901,0.,&req)
                ==HECS_ADM_OK,
            "post_revision_recovery");

        before=state;
        res_before=res;

        require(
            hecs_admission_finish(
                &state,2,901,1.,0.,1,1,&res)
                ==HECS_ADM_INVALID,
            "unsolicited_refresh");

        require(
            memcmp(&state,&before,
                sizeof(state))==0 &&
            memcmp(&res,&res_before,
                sizeof(res))==0,
            "unsolicited_refresh_conservation");

        require(
            hecs_admission_finish(
                &state,2,901,1.,0.,1,0,&res)
                ==HECS_ADM_OK,
            "refresh_refusal_recovery");

        require(!res.eligible,
            "cache_refusal_conservation");
    }

    require(events>0,"events_exercised");
    require(dormant>0,"dormancy_exercised");
    require(selected>0,"selection_exercised");
    require(refusals>0,"refusals_exercised");

    printf("WORLDS=%u\n",WORLDS);
    printf("SEEDS=%u\n",SEEDS);
    printf("TICKS_PER_STREAM=%u\n",TICKS);

    printf("REQUESTS=%llu\n",
        (unsigned long long)requests);

    printf("REFRESH_REQUESTS=%llu\n",
        (unsigned long long)refreshes);

    printf("DORMANT_TICKS=%llu\n",
        (unsigned long long)dormant);

    printf("SELECTED_TICKS=%llu\n",
        (unsigned long long)selected);

    printf("EVENT_WAKES=%llu\n",
        (unsigned long long)events);

    printf("REFRESH_REFUSALS=%llu\n",
        (unsigned long long)refusals);

    printf("ADMISSION_STATE_BYTES=%zu\n",
        sizeof(hecs_admission));

    printf("ADMISSION_REQUEST_BYTES=%zu\n",
        sizeof(hecs_adm_request));

    printf("ADMISSION_RESULT_BYTES=%zu\n",
        sizeof(hecs_adm_result));

    printf("TOTAL_CHECKS=%llu\n",
        (unsigned long long)checks);

    puts("REVISION_INVALIDATION=PASS");
    puts("TRANSACTIONAL_CONSERVATION=PASS");
    puts("SEQUENCE_ENFORCEMENT=PASS");
    puts("DORMANT_REFRESH_CONSERVATION=PASS");
    puts("MISSING_CANDIDATE_FALLBACK=PASS");
    puts("MECHANICAL_QUALIFICATION=PASS");

    return 0;
}
