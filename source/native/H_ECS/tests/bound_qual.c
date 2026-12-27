#include "hecs_bound.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

static unsigned long long checks=0;
static volatile double sink=0;

static const hecs_id_limits id_limits={
    0.01,1e-10,8,1e-10,0.10,1.01
};

static void require(int ok,const char *label)
{
    checks++;

    if(!ok){
        fprintf(stderr,
            "FAIL=%s CHECK=%llu\n",
            label,checks);
        exit(1);
    }
}

static hecs_publication make_publication(
    hecs_family family,double *weights)
{
    hecs_publication p;

    memset(&p,0,sizeof(p));

    p.bank.family=family;
    p.bank.coefficients=weights;
    p.bank.count=hecs_coefficient_count(family);

    p.normalization.transform[0]=1;
    p.normalization.transform[3]=1;

    p.limits.state_limit=8;
    p.limits.action_limit=1;
    p.limits.max_transitions=32768;

    return p;
}

static void make_affine(
    double *w,double angle,
    double lambda,double nuisance,
    double bias)
{
    double c=cos(angle);
    double s=sin(angle);

    w[0]=bias*c;

    w[1]=lambda*c*c+nuisance*s*s;
    w[2]=(lambda-nuisance)*c*s;
    w[3]=0.04*c;

    w[4]=bias*s;

    w[5]=w[2];
    w[6]=lambda*s*s+nuisance*c*c;
    w[7]=0.04*s;
}

static void refuse_feedback(
    const hecs_bank_slot *slot,
    const hecs_bound_control *control,
    const hecs_state *state,
    const hecs_state *target,
    double rho,
    hecs_bound_status expected)
{
    double out=123456.75;

    require(
        hecs_bound_feedback(
            slot,control,state,target,rho,&out
        )==expected,
        "REFUSAL_STATUS"
    );

    require(
        out==123456.75,
        "REFUSAL_OUTPUT_CONSERVATION"
    );
}

static void lifecycle(void)
{
    double storage[40]={0};
    double weights[40]={0};

    hecs_bank_slot slot;
    hecs_revision revision;
    hecs_bound_control cache,old;

    hecs_state state={{0.1,-0.2}};
    hecs_state target={{0.2,0.1}};

    unsigned i;
    double max_delta=0;

    require(
        hecs_slot_init(
            &slot,storage,40,101,17,1
        )==HECS_PUB_OK,
        "INIT"
    );

    revision=slot.identity;

    memset(&cache,0xa5,sizeof(cache));
    memcpy(&old,&cache,sizeof(cache));

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_EMPTY,
        "EMPTY_PREPARE"
    );

    require(
        memcmp(&cache,&old,sizeof(cache))==0,
        "EMPTY_PREPARE_CONSERVATION"
    );

    for(i=0;i<65536;i++){
        hecs_publication p;
        double direct,bound,delta;

        make_affine(
            weights,
            (double)i*0.0007,
            0.995,
            -0.7,
            0.0001*(double)(i%11)
        );

        p=make_publication(
            HECS_AFFINE,weights
        );

        memcpy(&old,&cache,sizeof(old));

        require(
            hecs_slot_publish(
                &slot,&revision,&p,&revision
            )==HECS_PUB_OK,
            "PUBLISH"
        );

        if(i>0)
            refuse_feedback(
                &slot,&old,&state,&target,
                0.75,HECS_BOUND_REVISION
            );

        require(
            hecs_bound_prepare(
                &slot,&revision,&id_limits,&cache
            )==HECS_BOUND_OK,
            "IDENTIFY"
        );

        require(
            cache.identity.revision==
                revision.revision,
            "CACHE_REVISION"
        );

        require(
            hecs_feedback_compensated(
                &cache.identification,
                &state,&target,0.75,
                p.limits.action_limit,&direct
            )==HECS_OK,
            "DIRECT_FEEDBACK"
        );

        require(
            hecs_bound_feedback(
                &slot,&cache,&state,&target,
                0.75,&bound
            )==HECS_BOUND_OK,
            "BOUND_FEEDBACK"
        );

        require(
            memcmp(&direct,&bound,sizeof(double))==0,
            "BITWISE_CONTROL_PARITY"
        );

        delta=fabs(direct-bound);

        if(delta>max_delta)
            max_delta=delta;
    }

    require(
        hecs_slot_init(
            &slot,storage,40,101,17,2
        )==HECS_PUB_OK,
        "REINITIALIZE"
    );

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_REVISION
    );

    printf("IDENTIFIED_PUBLICATIONS=65536/65536\n");
    printf("STALE_CACHE_REFUSALS=65535/65535\n");
    printf("CONTROL_MAX_ABS_DELTA=%.12g\n",max_delta);
    printf("BITWISE_CONTROL_PARITY=PASS\n");
    printf("INCARNATION_REFUSAL=PASS\n");
}

static void boundaries(void)
{
    double storage[40]={0};
    double weights[40]={0};

    hecs_bank_slot slot;
    hecs_revision revision,wrong;
    hecs_bound_control cache,before;
    hecs_publication p;

    hecs_state state={{0.1,-0.2}};
    hecs_state target={{0.2,0.1}};

    double out;

    require(
        hecs_slot_init(
            &slot,storage,40,201,23,1
        )==HECS_PUB_OK,
        "BOUNDARY_INIT"
    );

    revision=slot.identity;

    make_affine(weights,0.4,0.995,-0.7,0);

    p=make_publication(
        HECS_AFFINE,weights
    );

    require(
        hecs_slot_publish(
            &slot,&revision,&p,&revision
        )==HECS_PUB_OK,
        "BOUNDARY_PUBLISH"
    );

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_OK,
        "BOUNDARY_PREPARE"
    );

    memcpy(&before,&cache,sizeof(before));

    wrong=revision;
    wrong.owner++;

    require(
        hecs_bound_prepare(
            &slot,&wrong,&id_limits,&cache
        )==HECS_BOUND_REVISION,
        "WRONG_OWNER"
    );

    require(
        memcmp(&cache,&before,sizeof(cache))==0,
        "CACHE_CONSERVATION"
    );

    cache.identity.owner++;

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_REVISION
    );

    cache=before;
    cache.identity.schema++;

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_REVISION
    );

    cache=before;

    refuse_feedback(
        &slot,&cache,&state,&target,
        1,HECS_BOUND_INVALID
    );

    refuse_feedback(
        &slot,&cache,&state,&target,
        -0.1,HECS_BOUND_INVALID
    );

    refuse_feedback(
        &slot,&cache,&state,&target,
        NAN,HECS_BOUND_INVALID
    );

    state.x[0]=NAN;

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_NUMERICAL
    );

    state.x[0]=9;

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_NUMERICAL
    );

    state.x[0]=0.1;
    target.x[0]=9;

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_NUMERICAL
    );

    target.x[0]=0.2;

    /*
     * Unidentifiable affine bank.
     */
    memset(weights,0,sizeof(weights));

    weights[1]=0.995;
    weights[6]=0.995;
    weights[3]=0.04;

    require(
        hecs_slot_publish(
            &slot,&revision,&p,&revision
        )==HECS_PUB_OK,
        "DEGENERATE_PUBLICATION"
    );

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_UNIDENTIFIED,
        "DEGENERATE_IDENTIFICATION"
    );

    require(
        cache.identification_status!=HECS_ID_OK,
        "NEGATIVE_IDENTIFICATION_CACHE"
    );

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_UNIDENTIFIED
    );

    /*
     * Nonlinear prediction remains available,
     * but affine identification is refused.
     */
    p=make_publication(
        HECS_CUBIC_SHARED,weights
    );

    require(
        hecs_slot_publish(
            &slot,&revision,&p,&revision
        )==HECS_PUB_OK,
        "NONLINEAR_PUBLICATION"
    );

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_UNIDENTIFIED,
        "NONLINEAR_IDENTIFICATION"
    );

    refuse_feedback(
        &slot,&cache,&state,&target,
        0.75,HECS_BOUND_UNIDENTIFIED
    );

    make_affine(weights,0.4,0.995,-0.7,0);

    p=make_publication(
        HECS_AFFINE,weights
    );

    p.limits.action_limit=0.01;

    require(
        hecs_slot_publish(
            &slot,&revision,&p,&revision
        )==HECS_PUB_OK,
        "RECOVERY_PUBLICATION"
    );

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_OK,
        "RECOVERY_IDENTIFICATION"
    );

    require(
        hecs_bound_feedback(
            &slot,&cache,&state,&target,
            0.75,&out
        )==HECS_BOUND_OK,
        "RECOVERY_FEEDBACK"
    );

    require(
        fabs(out)<=0.01,
        "PUBLISHED_ACTION_LIMIT"
    );

    printf("OWNER_SCHEMA_REFUSAL=PASS\n");
    printf("NUMERICAL_REFUSAL=PASS\n");
    printf("NEGATIVE_IDENTIFICATION_CACHE=PASS\n");
    printf("NONLINEAR_REFUSAL=PASS\n");
    printf("PUBLISHED_LIMIT_ENFORCEMENT=PASS\n");
    printf("FAILURE_OUTPUT_CONSERVATION=PASS\n");
    printf("RECOVERY=PASS\n");
}

static double now_ns(void)
{
    return 1e9*(double)clock()/CLOCKS_PER_SEC;
}

static int compare_double(
    const void *a,const void *b)
{
    double x=*(const double *)a;
    double y=*(const double *)b;
    return (x>y)-(x<y);
}

static void benchmark(void)
{
    double storage[8]={0};
    double weights[8]={0};

    hecs_bank_slot slot;
    hecs_revision revision;
    hecs_bound_control cache;
    hecs_publication p;

    hecs_state state={{0.1,-0.2}};
    hecs_state target={{0.2,0.1}};

    double timings[3][21];

    unsigned r,pass,i;

    require(
        hecs_slot_init(
            &slot,storage,8,301,17,1
        )==HECS_PUB_OK,
        "BENCH_INIT"
    );

    revision=slot.identity;

    make_affine(weights,0.4,0.995,-0.7,0);

    p=make_publication(
        HECS_AFFINE,weights
    );

    require(
        hecs_slot_publish(
            &slot,&revision,&p,&revision
        )==HECS_PUB_OK,
        "BENCH_PUBLISH"
    );

    require(
        hecs_bound_prepare(
            &slot,&revision,&id_limits,&cache
        )==HECS_BOUND_OK,
        "BENCH_PREPARE"
    );

    for(r=0;r<21;r++)
    for(pass=0;pass<3;pass++){
        unsigned arm=(pass+r)%3;
        double start=now_ns();

        for(i=0;i<16384;i++){
            double out;

            state.x[0]=
                0.1+(double)(i%97)*0.0001;

            if(arm==0){
                require(
                    hecs_feedback_compensated(
                        &cache.identification,
                        &state,&target,0.75,
                        1,&out
                    )==HECS_OK,
                    "BENCH_DIRECT"
                );

                sink+=out;
            }else if(arm==1){
                require(
                    hecs_bound_feedback(
                        &slot,&cache,
                        &state,&target,
                        0.75,&out
                    )==HECS_BOUND_OK,
                    "BENCH_BOUND"
                );

                sink+=out;
            }else{
                require(
                    hecs_bound_prepare(
                        &slot,&revision,
                        &id_limits,&cache
                    )==HECS_BOUND_OK,
                    "BENCH_IDENTIFICATION"
                );

                sink+=cache.identification.eigenvalue;
            }
        }

        timings[arm][r]=
            (now_ns()-start)/16384;
    }

    for(i=0;i<3;i++)
        qsort(
            timings[i],21,sizeof(double),
            compare_double
        );

    printf("BENCH DIRECT_CONTROL_NS=%.3f\n",
           timings[0][10]);

    printf("BENCH BOUND_CONTROL_NS=%.3f\n",
           timings[1][10]);

    printf("BENCH IDENTIFICATION_NS=%.3f\n",
           timings[2][10]);

    printf("BENCH_CHECKSUM=%.12g\n",sink);
}

int main(void)
{
    lifecycle();
    boundaries();
    benchmark();

    printf("BOUND_CONTROL_BYTES=%zu\n",
           sizeof(hecs_bound_control));

    printf("AFFINE_WITH_CONTROL_BYTES=%zu\n",
           sizeof(hecs_bank_slot)+
           8*sizeof(double)+
           sizeof(hecs_bound_control));

    printf("TOTAL_CHECKS=%llu\n",checks);
    printf("QUALIFICATION=PASS\n");

    return 0;
}
