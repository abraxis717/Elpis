#include "hecs_temporal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define N 8704u
#define SEEDS 16u
#define WORLDS 6u

static float series[N];
static uint64_t rng;
static uint64_t checks;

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

static void require(int ok,const char *label)
{
    checks++;

    if(!ok){
        fprintf(stderr,
            "FAILED=%s CHECK=%llu\n",
            label,
            (unsigned long long)checks);

        exit(1);
    }
}

static void generate(unsigned world,unsigned seed)
{
    unsigned i;
    double a=0.,b=0.;

    rng=UINT64_C(271800001)+
        world*UINT64_C(1000033)+
        seed*UINT64_C(7919);

    for(i=0;i<N;i++){
        double x=0.;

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
            x=sin((double)i*.15)+.03*noise();
            break;
        case 4:
            x=((i/512u)%2?
                1.6*a-.81*b:
                .7*a)+.15*noise();
            break;
        default:
            x=.9*a-.3*b+.4*noise();
            break;
        }

        series[i]=(float)x;
        b=a;
        a=x;
    }
}

static void failure_check(
    hecs_temporal *state,
    hecs_temp_history *history,
    uint64_t tick,
    hecs_temp_status expected)
{
    unsigned char before[sizeof(*state)];
    unsigned char guard[sizeof(hecs_temp_result)];
    hecs_temp_result result;

    memcpy(before,state,sizeof(before));
    memset(&result,0xA5,sizeof(result));
    memcpy(guard,&result,sizeof(guard));

    require(
        hecs_temporal_forecast(
            state,history,tick,&result)==expected,
        "failure_status"
    );

    require(
        memcmp(before,state,sizeof(before))==0,
        "failure_state_conservation"
    );

    require(
        memcmp(guard,&result,sizeof(guard))==0,
        "failure_output_conservation"
    );
}

int main(void)
{
    uint64_t requests=0,accepted=0,refused=0;
    uint64_t slides=0,rebuilds=0,rebases=0;
    uint64_t dormant=0,revision_changes=0;

    double max_error=0.;

    unsigned w,s,t,j;

    for(w=0;w<WORLDS;w++){
        for(s=0;s<SEEDS;s++){
            hecs_temporal state;
            hecs_temp_history history;

            generate(w,s);
            hecs_temporal_init(&state);

            history.samples=series;
            history.count=N;
            history.first_tick=0;
            history.revision=1;

            for(t=511;t<N;t++){
                hecs_temporal reference;
                hecs_temp_result a,b;
                hecs_temp_status sa,sb;

                /*
                 * Sparse requests, long gaps and
                 * clustered observation regimes.
                 */
                if(t%8u!=7u ||
                   ((t/512u)%3u==1u &&
                    t%512u>=64u)){
                    dormant++;
                    continue;
                }

                if(t>=4608u)
                    history.revision=2;

                hecs_temporal_init(&reference);

                sa=hecs_temporal_forecast(
                    &state,&history,t,&a);

                sb=hecs_temporal_forecast(
                    &reference,&history,t,&b);

                requests++;

                require(sa==sb,
                    "rebuild_status_parity");

                if(sa!=HECS_TEMP_OK){
                    refused++;
                    continue;
                }

                accepted++;

                require(a.tick==t &&
                        a.revision==history.revision,
                        "result_lineage");

                require(
                    a.slides<=HECS_TEMP_CATCHUP,
                    "bounded_catchup");

                slides+=a.slides;

                if(a.operation>=HECS_TEMP_REBUILD)
                    rebuilds++;

                if(a.operation==HECS_TEMP_PERIODIC)
                    rebases++;

                if(a.operation==HECS_TEMP_REVISION)
                    revision_changes++;

                for(j=0;j<HECS_TEMP_HORIZON;j++){
                    double error=fabs(
                        a.values[j]-b.values[j])/
                        (1.+fabs(a.values[j])+
                            fabs(b.values[j]));

                    require(isfinite(error),
                        "finite_forecast");

                    require(error<=1e-8,
                        "reconstruction_parity");

                    if(error>max_error)
                        max_error=error;
                }
            }

            history.revision=1;

            failure_check(
                &state,&history,N-1,
                HECS_TEMP_STALE);

            history.revision=2;

            failure_check(
                &state,&history,state.last-1,
                HECS_TEMP_STALE);

            failure_check(
                &state,&history,N,
                HECS_TEMP_INVALID);

            history.revision=3;
            series[N-1]=NAN;

            failure_check(
                &state,&history,N-1,
                HECS_TEMP_NUMERICAL);
        }
    }

    require(accepted>0,"accepted_forecasts");
    require(slides>0,"incremental_execution");
    require(rebases>0,"periodic_rebase");
    require(revision_changes==WORLDS*SEEDS,
        "revision_reconstruction");

    /*
     * Exercise minimal caller history, duplicate
     * requests and unavailable historical overlap.
     */
    {
        hecs_temporal state;
        hecs_temp_history history;
        hecs_temp_result a,b;

        generate(1,99);
        hecs_temporal_init(&state);

        history.samples=series;
        history.count=512;
        history.first_tick=100000;
        history.revision=1;

        require(
            hecs_temporal_forecast(
                &state,&history,100511,&a)
                ==HECS_TEMP_OK,
            "minimal_window");

        require(
            hecs_temporal_forecast(
                &state,&history,100511,&b)
                ==HECS_TEMP_OK,
            "duplicate_request");

        require(
            b.operation==HECS_TEMP_REUSE &&
            b.slides==0,
            "duplicate_reuse");

        require(
            memcmp(a.values,b.values,
                sizeof(a.values))==0,
            "duplicate_parity");

        history.samples=series+8;
        history.first_tick+=8;

        require(
            hecs_temporal_forecast(
                &state,&history,100519,&b)
                ==HECS_TEMP_OK,
            "unavailable_overlap");

        require(
            b.operation==HECS_TEMP_REBUILD,
            "overlap_reconstruction");
    }

    printf("WORLDS=%u\n",WORLDS);
    printf("SEEDS=%u\n",SEEDS);
    printf("REQUESTS=%llu\n",
        (unsigned long long)requests);
    printf("ACCEPTED=%llu\n",
        (unsigned long long)accepted);
    printf("REFUSED=%llu\n",
        (unsigned long long)refused);
    printf("SLIDES=%llu\n",
        (unsigned long long)slides);
    printf("REBUILDS=%llu\n",
        (unsigned long long)rebuilds);
    printf("PERIODIC_REBASES=%llu\n",
        (unsigned long long)rebases);
    printf("REVISION_REBUILDS=%llu\n",
        (unsigned long long)revision_changes);
    printf("UNREQUESTED_TICKS=%llu\n",
        (unsigned long long)dormant);
    printf("MAX_RECONSTRUCTION_ERROR=%.12g\n",
        max_error);
    printf("ESTIMATOR_BYTES=%zu\n",
        sizeof(hecs_temporal));
    printf("HISTORY_DESCRIPTOR_BYTES=%zu\n",
        sizeof(hecs_temp_history));
    printf("FORECAST_RESULT_BYTES=%zu\n",
        sizeof(hecs_temp_result));
    printf("TOTAL_CHECKS=%llu\n",
        (unsigned long long)checks);

    puts("RECONSTRUCTION_PARITY=PASS");
    puts("REVISION_CONSERVATION=PASS");
    puts("FAILURE_OUTPUT_CONSERVATION=PASS");
    puts("FAILURE_STATE_CONSERVATION=PASS");
    puts("BOUNDED_CATCHUP=PASS");
    puts("HISTORY_OVERLAP_RECOVERY=PASS");
    puts("DUPLICATE_REQUEST_REUSE=PASS");
    puts("MECHANICAL_QUALIFICATION=PASS");

    return 0;
}
