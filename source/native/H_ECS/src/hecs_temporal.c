#include "hecs_temporal.h"
#include "hecs.h"
#include <math.h>
#include <string.h>

#define HISTORY HECS_TEMP_HISTORY
#define HORIZON HECS_TEMP_HORIZON

typedef hecs_temp_stats sufficient_stats;

typedef struct {
    double c0,c1,c2;
    double mean,scale;
} affine_fit;


static void triplet(
    sufficient_stats *s,
    double a,double b,double y,
    double sign)
{
    s->a+=sign*a;
    s->b+=sign*b;
    s->y+=sign*y;

    s->aa+=sign*a*a;
    s->ab+=sign*a*b;
    s->bb+=sign*b*b;
    s->ay+=sign*a*y;
    s->by+=sign*b*y;
}

static int stats_init(
    sufficient_stats *s,
    const float *x)
{
    sufficient_stats v={0};
    unsigned i;

    for(i=0;i<HISTORY;i++){
        double d=x[i];

        if(!isfinite(d))
            return 0;

        v.sum+=d;
        v.sum2+=d*d;
    }

    for(i=2;i<HISTORY;i++)
        triplet(
            &v,x[i-1],x[i-2],x[i],1.);

    *s=v;

    return 1;
}

static int stats_slide(
    sufficient_stats *s,
    const float *x)
{
    double incoming=x[HISTORY];
    double outgoing=x[0];

    if(!isfinite(incoming))
        return 0;

    s->sum+=incoming-outgoing;

    s->sum2+=
        incoming*incoming-
        outgoing*outgoing;

    triplet(
        s,x[1],x[0],x[2],-1.);

    triplet(
        s,x[511],x[510],incoming,1.);

    s->updates++;

    return 1;
}

static int stats_fit(
    const sufficient_stats *s,
    affine_fit *fit)
{
    const double n=510.;

    double mean=s->sum/512.;
    double variance=
        s->sum2/512.-mean*mean;

    double scale;
    double invvar;

    double ma,mb,my;
    double aa,ab,bb,ay,by;
    double ridge,det;

    affine_fit v;

    if(!isfinite(variance))
        return 0;

    /*
     * A tiny negative variance may arise
     * from cancellation. Materially
     * negative variance is refused.
     */

    if(variance<
       -1e-12*(1.+fabs(s->sum2/512.)))
        return 0;

    scale=fmax(
        .1,sqrt(fmax(0.,variance)));

    invvar=1./(scale*scale);

    ma=(s->a/n-mean)/scale;
    mb=(s->b/n-mean)/scale;
    my=(s->y/n-mean)/scale;

    aa=(s->aa-s->a*s->a/n)*invvar;
    ab=(s->ab-s->a*s->b/n)*invvar;
    bb=(s->bb-s->b*s->b/n)*invvar;

    ay=(s->ay-s->a*s->y/n)*invvar;
    by=(s->by-s->b*s->y/n)*invvar;

    ridge=1e-6*(1.+aa+bb);

    aa+=ridge;
    bb+=ridge;

    det=aa*bb-ab*ab;

    if(!isfinite(det)||det<=1e-14)
        return 0;

    v.c1=(bb*ay-ab*by)/det;
    v.c2=(aa*by-ab*ay)/det;

    v.c0=my-v.c1*ma-v.c2*mb;

    v.mean=mean;
    v.scale=scale;

    if(!isfinite(v.c0)||
       !isfinite(v.c1)||
       !isfinite(v.c2))
        return 0;

    if(!(fabs(v.c2)<1. &&
         1.-v.c1-v.c2>0. &&
         1.+v.c1-v.c2>0.))
        return 0;

    *fit=v;

    return 1;
}

static int kernel_rollout(
    const affine_fit *f,
    const float *x,
    double q[48])
{
    double coefficients[8]={
        f->c0,f->c1,f->c2,0.,
        0.,1.,0.,0.
    };

    hecs_bank bank;
    hecs_limits limits={32.,1.,16};

    hecs_state z,next;

    double result[48];

    unsigned i;

    bank.family=HECS_AFFINE;
    bank.coefficients=coefficients;
    bank.count=8;

    z.x[0]=(x[511]-f->mean)/f->scale;
    z.x[1]=(x[510]-f->mean)/f->scale;

    for(i=0;i<HORIZON;i++){
        double v;

        if(hecs_predict(
            &bank,&z,0.,&limits,&next)
            !=HECS_OK)
            return 0;

        v=f->mean+f->scale*next.x[0];

        if(!isfinite(v))
            return 0;

        result[3*i]=v;
        result[3*i+1]=v;
        result[3*i+2]=v;

        z=next;
    }

    memcpy(q,result,sizeof(result));

    return 1;
}

void hecs_temporal_init(hecs_temporal *state)
{
    if(state)
        memset(state,0,sizeof(*state));
}

static int finite_window(const float *x)
{
    unsigned i;

    for(i=0;i<HISTORY;i++)
        if(!isfinite((double)x[i]))
            return 0;

    return 1;
}

static int finite_stats(const sufficient_stats *s)
{
    return
        isfinite(s->sum) &&
        isfinite(s->sum2) &&
        isfinite(s->a) &&
        isfinite(s->b) &&
        isfinite(s->y) &&
        isfinite(s->aa) &&
        isfinite(s->ab) &&
        isfinite(s->bb) &&
        isfinite(s->ay) &&
        isfinite(s->by);
}

hecs_temp_status hecs_temporal_forecast(
    hecs_temporal *state,
    const hecs_temp_history *history,
    uint64_t tick,
    hecs_temp_result *result)
{
    hecs_temporal next;
    hecs_temp_result output;
    affine_fit fit;

    uint64_t offset,start,delta=0;
    unsigned operation=HECS_TEMP_REBUILD;
    unsigned slides=0;
    unsigned rebuild=1;
    unsigned i;

    const float *window;
    double q[48];

    if(!state || !history || !result ||
       !history->samples ||
       history->revision==0 ||
       history->count<HISTORY)
        return HECS_TEMP_INVALID;

    if(tick<history->first_tick)
        return HECS_TEMP_INVALID;

    offset=tick-history->first_tick;

    if(offset>=history->count ||
       offset<HISTORY-1u)
        return HECS_TEMP_INVALID;

    if(state->valid){
        if(history->revision<state->revision)
            return HECS_TEMP_STALE;

        if(history->revision==state->revision &&
           tick<state->last)
            return HECS_TEMP_STALE;

        if(state->origin>state->last)
            return HECS_TEMP_INVALID;
    }

    start=tick-(HISTORY-1u);

    window=history->samples+
        (size_t)(offset-(HISTORY-1u));

    next=*state;
    memset(&output,0,sizeof(output));

    if(state->valid){
        if(history->revision!=state->revision){
            operation=HECS_TEMP_REVISION;
        }else{
            delta=tick-state->last;

            if(tick-state->origin>=HECS_TEMP_REBASE){
                operation=HECS_TEMP_PERIODIC;
            }else if(delta<=HECS_TEMP_CATCHUP &&
                     delta<=start-history->first_tick){
                rebuild=0;

                operation=delta?
                    HECS_TEMP_SLIDE:
                    HECS_TEMP_REUSE;
            }
        }
    }

    if(rebuild){
        if(!finite_window(window) ||
           !stats_init(&next.stats,window))
            return HECS_TEMP_NUMERICAL;

        next.origin=tick;
    }else{
        const float *old=window-(size_t)delta;

        for(i=0;i<(unsigned)delta;i++){
            const float *p=old+i;

            /*
             * Validate the samples actually consumed
             * by the incremental update.
             */
            if(!isfinite((double)p[0]) ||
               !isfinite((double)p[1]) ||
               !isfinite((double)p[2]) ||
               !isfinite((double)p[510]) ||
               !isfinite((double)p[511]) ||
               !isfinite((double)p[512]))
                return HECS_TEMP_NUMERICAL;

            if(!stats_slide(&next.stats,p))
                return HECS_TEMP_NUMERICAL;

            slides++;
        }
    }

    if(!finite_stats(&next.stats) ||
       !stats_fit(&next.stats,&fit) ||
       !kernel_rollout(&fit,window,q))
        return HECS_TEMP_NUMERICAL;

    next.valid=1;
    next.last=tick;
    next.revision=history->revision;

    for(i=0;i<HORIZON;i++)
        output.values[i]=q[3u*i];

    output.revision=history->revision;
    output.tick=tick;
    output.operation=operation;
    output.slides=slides;

    *state=next;
    *result=output;

    return HECS_TEMP_OK;
}
