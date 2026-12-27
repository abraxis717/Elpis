#include "hecs_temporal.h"
#include "hecs_admission.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define N 8704u
#define FIRST 511u
#define WORLDS 8u
#define SEEDS 32u
#define DELAY HECS_ADM_DELAY

static float series[N];
static uint64_t rng;
static uint64_t checks;

typedef struct {
    hecs_temp_result result;
    unsigned valid;
} forecast_cache;

typedef struct {
    double prediction[3];
    uint64_t target;
    uint64_t revision;
    unsigned valid;
} pending;

typedef struct {
    double loss[3];
    uint64_t scored;
    uint64_t ticks;
    uint64_t refresh_all;
    uint64_t refresh_sparse;
    uint64_t refused_all;
    uint64_t refused_sparse;
    uint64_t dormant;
    uint64_t selected;
    uint64_t events;
    uint64_t cache_reads;
    uint64_t revisions;
    uint64_t forced_refusals;
} metrics;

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

static uint64_t next_random(void)
{
    uint64_t z;

    rng+=UINT64_C(0x9e3779b97f4a7c15);
    z=rng;

    z=(z^(z>>30))*
        UINT64_C(0xbf58476d1ce4e5b9);

    z=(z^(z>>27))*
        UINT64_C(0x94d049bb133111eb);

    return z^(z>>31);
}

static double noise(void)
{
    return 2.0*
        (double)(next_random()>>11)/
        9007199254740992.0-1.0;
}

static void generate(unsigned world,unsigned seed)
{
    unsigned t;
    double a=0.,b=0.;

    rng=UINT64_C(271820001)+
        world*UINT64_C(1000033)+
        seed*UINT64_C(7919);

    for(t=0;t<N;t++){
        double x;

        switch(world){
        case 0:
            x=noise();
            break;

        case 1:
            x=.85*a+.15*noise();
            break;

        case 2:
            x=1.6*a-.81*b+.1*noise();
            break;

        case 3:
            x=sin((double)t*.15)+.03*noise();
            break;

        case 4:
            x=((t/512u)%2?
                1.6*a-.81*b:
                .7*a)+.15*noise();
            break;

        case 5:
            x=.9*a-.3*b+.4*noise();
            break;

        case 6:
            x=((t/1024u)%2)?
                sin((double)t*.23)+.1*noise():
                1.6*a-.81*b+.1*noise();
            break;

        default:
            x=2.+.8*(a-2.)+.1*noise();

            if(t%1024u==0)
                x+=1.;

            break;
        }

        require(isfinite(x),"finite_world");

        series[t]=(float)x;
        b=a;
        a=x;
    }
}

static int cache_read(
    const forecast_cache *cache,
    uint64_t revision,
    uint64_t tick,
    double *value)
{
    uint64_t age,index;
    double v;

    if(!cache->valid ||
       cache->result.revision!=revision ||
       tick<cache->result.tick)
        return 0;

    age=tick-cache->result.tick;

    /*
     * A cache is valid for eight observation ticks,
     * regardless of the remaining forecast horizon.
     */
    if(age>=HECS_ADM_REFRESH)
        return 0;

    index=age+DELAY-1u;

    if(index>=HECS_TEMP_HORIZON)
        return 0;

    v=cache->result.values[index];

    if(!isfinite(v))
        return 0;

    *value=v;

    return 1;
}

static int refresh(
    hecs_temporal *estimator,
    forecast_cache *cache,
    const hecs_temp_history *history,
    uint64_t tick)
{
    hecs_temp_result result;

    hecs_temp_status status=
        hecs_temporal_forecast(
            estimator,history,tick,&result);

    cache->valid=0;

    if(status!=HECS_TEMP_OK){
        require(status==HECS_TEMP_NUMERICAL,
            "expected_forecast_refusal");

        return 0;
    }

    require(result.revision==history->revision &&
            result.tick==tick,
            "forecast_lineage");

    require(result.slides<=HECS_TEMP_CATCHUP,
            "forecast_work_bound");

    cache->result=result;
    cache->valid=1;

    return 1;
}

static void cache_boundary_qualification(void)
{
    forecast_cache cache;
    double value;
    unsigned i;

    memset(&cache,0,sizeof(cache));

    cache.valid=1;
    cache.result.revision=7;
    cache.result.tick=1000;

    for(i=0;i<HECS_TEMP_HORIZON;i++)
        cache.result.values[i]=(double)(i+1);

    for(i=0;i<HECS_ADM_REFRESH;i++){
        require(
            cache_read(&cache,7,1000+i,&value),
            "cache_window");

        require(value==(double)(i+DELAY),
            "cache_horizon_alignment");
    }

    value=-123.;

    require(
        !cache_read(&cache,7,1008,&value),
        "expired_cache");

    require(value==-123.,
        "expired_cache_output_conservation");

    require(
        !cache_read(&cache,8,1000,&value),
        "revision_cache_refusal");

    require(value==-123.,
        "revision_cache_output_conservation");

    require(
        !cache_read(&cache,7,999,&value),
        "future_cache_refusal");

    cache.result.values[DELAY-1u]=NAN;

    require(
        !cache_read(&cache,7,1000,&value),
        "nonfinite_cache_refusal");

    require(value==-123.,
        "nonfinite_cache_output_conservation");

    cache.valid=0;

    require(
        !cache_read(&cache,7,1000,&value),
        "invalid_cache_refusal");
}

static void run_stream(
    unsigned world,unsigned seed,metrics *m)
{
    hecs_temporal all,sparse;
    hecs_admission admission;

    forecast_cache ac,sc;
    pending records[DELAY];

    hecs_temp_history history;

    uint64_t revision=1;
    unsigned origin=FIRST;
    unsigned t;

    generate(world,seed);

    hecs_temporal_init(&all);
    hecs_temporal_init(&sparse);
    hecs_admission_init(&admission);

    memset(&ac,0,sizeof(ac));
    memset(&sc,0,sizeof(sc));
    memset(records,0,sizeof(records));

    history.samples=series;
    history.first_tick=0;
    history.revision=revision;

    for(t=FIRST;t<N;t++){
        hecs_adm_request request;
        hecs_adm_result result;

        unsigned age;
        unsigned valid,ok=0;
        unsigned forced=0;

        double baseline=series[t];
        double unconditional=baseline;
        double candidate=baseline;

        unsigned char sparse_before[
            sizeof(hecs_temporal)];

        pending *p;

        /*
         * Revision boundary: previous outstanding
         * predictions must not mature into new lineage.
         */
        if(t==FIRST+4096u){
            revision++;
            origin=t;

            ac.valid=0;
            sc.valid=0;

            memset(records,0,sizeof(records));

            m->revisions++;
        }

        age=t-origin;

        /*
         * Publish only the observation prefix
         * available at the current tick.
         */
        history.count=(size_t)t+1u;
        history.revision=revision;

        p=&records[age%DELAY];

        if(age>=DELAY){
            unsigned i;

            require(p->valid &&
                    p->target==t &&
                    p->revision==revision,
                    "matured_prediction_lineage");

            for(i=0;i<3;i++){
                double e=fabs(
                    p->prediction[i]-
                    (double)series[t]);

                require(isfinite(e),
                    "finite_matured_error");

                m->loss[i]+=e;
            }

            m->scored++;
            p->valid=0;
        }

        /*
         * Unconditional eight-tick refresh arm.
         */
        if(age%HECS_ADM_REFRESH==0){
            m->refresh_all++;

            if(!refresh(
                &all,&ac,&history,t))
                m->refused_all++;
        }

        (void)cache_read(
            &ac,revision,t,&unconditional);

        /*
         * Admission observes the current value,
         * then requests prospective computation.
         */
        require(
            hecs_admission_begin(
                &admission,revision,t,
                (double)series[t],&request)
                ==HECS_ADM_OK,
            "admission_begin");

        require(request.revision==revision &&
                request.tick==t,
                "admission_request_lineage");

        require(!request.refresh ||
                request.enabled,
                "dormant_refresh");

        memcpy(sparse_before,&sparse,
            sizeof(sparse_before));

        if(!request.enabled)
            sc.valid=0;

        if(request.refresh){
            m->refresh_sparse++;

            /*
             * Separate fault-injection streams:
             * seed 31 deliberately withholds some
             * requested refreshes.
             */
            forced=
                seed==SEEDS-1u &&
                age%128u==0;

            if(forced){
                sc.valid=0;
                m->forced_refusals++;
            }else{
                ok=(unsigned)refresh(
                    &sparse,&sc,&history,t);
            }

            if(!ok)
                m->refused_sparse++;
        }

        if(!request.refresh || forced)
            require(
                memcmp(sparse_before,&sparse,
                    sizeof(sparse_before))==0,
                "unrequested_estimator_conservation");

        valid=request.enabled &&
            cache_read(
                &sc,revision,t,&candidate);

        if(valid){
            m->cache_reads++;

            require(
                t-sc.result.tick<
                    HECS_ADM_REFRESH,
                "cache_age_bound");

            require(
                sc.result.revision==revision,
                "cache_revision_bound");
        }

        require(
            hecs_admission_finish(
                &admission,revision,t,
                baseline,candidate,
                valid,ok,&result)
                ==HECS_ADM_OK,
            "admission_finish");

        require(
            result.revision==revision &&
            result.tick==t,
            "selection_lineage");

        require(
            !result.selected ||
            (valid && request.enabled),
            "selection_authority");

        require(
            result.prediction==
                (result.selected?
                    candidate:baseline),
            "selection_value");

        if(!valid)
            require(
                !result.selected &&
                !result.eligible &&
                result.prediction==baseline,
                "missing_forecast_fallback");

        if(forced)
            require(!result.selected,
                "failed_refresh_fallback");

        if(age==0)
            require(
                request.refresh &&
                !result.selected,
                "revision_warmup");

        require(!p->valid,
            "pending_slot_available");

        p->prediction[0]=baseline;
        p->prediction[1]=unconditional;
        p->prediction[2]=result.prediction;

        p->target=(uint64_t)t+DELAY;
        p->revision=revision;
        p->valid=1;

        m->ticks++;
        m->dormant+=!request.enabled;
        m->selected+=result.selected;
        m->events+=request.event;
    }
}

int main(void)
{
    unsigned w,s;

    uint64_t total_ticks=0;
    uint64_t total_scored=0;
    uint64_t total_all=0;
    uint64_t total_sparse=0;
    uint64_t total_selected=0;
    uint64_t total_events=0;
    uint64_t total_forced=0;
    uint64_t total_revisions=0;

    cache_boundary_qualification();

    puts("CACHE_BOUNDARY_QUALIFICATION=PASS");

    for(w=0;w<WORLDS;w++){
        metrics m={0};
        metrics fault={0};

        for(s=0;s<SEEDS;s++){
            run_stream(
                w,s,
                s==SEEDS-1u?&fault:&m);
        }

        require(m.scored>0,
            "scored_predictions");

        require(
            m.refresh_sparse<=m.refresh_all,
            "refresh_budget");

        require(
            fault.refresh_sparse<=fault.refresh_all,
            "fault_refresh_budget");

        require(fault.forced_refusals>0,
            "fault_injection_exercised");

        require(
            m.revisions==SEEDS-1u &&
            fault.revisions==1,
            "revision_accounting");

        printf(
            "WORLD=%u SEEDS=%u "
            "SCORED=%llu "
            "BASELINE_MAE=%.12g "
            "UNCONDITIONAL_MAE=%.12g "
            "SELECTIVE_MAE=%.12g "
            "REFRESH_ALL=%llu "
            "REFRESH_SPARSE=%llu "
            "REFUSED_ALL=%llu "
            "REFUSED_SPARSE=%llu "
            "DORMANT=%llu "
            "SELECTED=%llu "
            "EVENTS=%llu "
            "CACHE_READS=%llu\n",
            w,SEEDS-1u,
            (unsigned long long)m.scored,
            m.loss[0]/(double)m.scored,
            m.loss[1]/(double)m.scored,
            m.loss[2]/(double)m.scored,
            (unsigned long long)m.refresh_all,
            (unsigned long long)m.refresh_sparse,
            (unsigned long long)m.refused_all,
            (unsigned long long)m.refused_sparse,
            (unsigned long long)m.dormant,
            (unsigned long long)m.selected,
            (unsigned long long)m.events,
            (unsigned long long)m.cache_reads);

        printf(
            "FAULT_WORLD=%u "
            "FORCED_REFUSALS=%llu "
            "SELECTIVE_MAE=%.12g\n",
            w,
            (unsigned long long)
                fault.forced_refusals,
            fault.loss[2]/(double)fault.scored);

        total_ticks+=m.ticks+fault.ticks;
        total_scored+=m.scored+fault.scored;

        total_all+=m.refresh_all;
        total_sparse+=m.refresh_sparse;
        total_selected+=m.selected;
        total_events+=m.events;

        total_forced+=fault.forced_refusals;

        total_revisions+=
            m.revisions+fault.revisions;
    }

    require(total_sparse<total_all,
        "aggregate_refresh_saving");

    require(total_selected>0,
        "alternative_selection_exercised");

    require(total_forced>0,
        "refresh_failure_exercised");

    printf("TOTAL_TICKS=%llu\n",
        (unsigned long long)total_ticks);

    printf("TOTAL_SCORED=%llu\n",
        (unsigned long long)total_scored);

    printf("TOTAL_REFRESH_ALL=%llu\n",
        (unsigned long long)total_all);

    printf("TOTAL_REFRESH_SPARSE=%llu\n",
        (unsigned long long)total_sparse);

    printf("TOTAL_SELECTED=%llu\n",
        (unsigned long long)total_selected);

    printf("TOTAL_EVENT_WAKES=%llu\n",
        (unsigned long long)total_events);

    printf("TOTAL_FORCED_REFUSALS=%llu\n",
        (unsigned long long)total_forced);

    printf("TOTAL_REVISION_CHANGES=%llu\n",
        (unsigned long long)total_revisions);

    printf("REFRESH_SAVING_PCT=%.9f\n",
        100.*(1.-(double)total_sparse/
                    (double)total_all));

    printf("ESTIMATOR_BYTES=%zu\n",
        sizeof(hecs_temporal));

    printf("ADMISSION_BYTES=%zu\n",
        sizeof(hecs_admission));

    printf("CALLER_CACHE_BYTES=%zu\n",
        sizeof(forecast_cache));

    printf("TEMPORAL_COMBINED_BYTES=%zu\n",
        sizeof(hecs_temporal)+
        sizeof(hecs_admission)+
        sizeof(forecast_cache));

    printf("TOTAL_CHECKS=%llu\n",
        (unsigned long long)checks);

    puts("NATIVE_TEMPORAL_COMPOSITION=PASS");
    puts("CACHE_HORIZON_ALIGNMENT=PASS");
    puts("CACHE_REVISION_CONSERVATION=PASS");
    puts("UNREQUESTED_ESTIMATOR_CONSERVATION=PASS");
    puts("REFRESH_FAILURE_FALLBACK=PASS");
    puts("MATURATION_LINEAGE=PASS");
    puts("OBSERVATION_PREFIX_ONLY=PASS");
    puts("MECHANICAL_QUALIFICATION=PASS");

    return 0;
}
