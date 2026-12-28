#include "nanogpt.h"
#include <math.h>
#include <string.h>

#define NGPT_EPS 1e-5f

static void matvec(unsigned rows, unsigned cols,
                   const float *matrix,const float *x,float *out)
{
    unsigned i,j;
    for(i=0;i<rows;i++){
        float total=0.f;
        for(j=0;j<cols;j++) total+=matrix[i*cols+j]*x[j];
        out[i]=total;
    }
}

static int normvec(const float *x,const float *gain,const float *bias,
                   float *out)
{
    unsigned i;
    float mean=0.f,variance=0.f,inv;
    for(i=0;i<NGPT_WIDTH;i++) mean+=x[i];
    mean/=NGPT_WIDTH;
    for(i=0;i<NGPT_WIDTH;i++){
        float diff=x[i]-mean;
        variance+=diff*diff;
    }
    variance/=NGPT_WIDTH;
    if(!isfinite(variance)) return 0;
    inv=1.f/sqrtf(variance+NGPT_EPS);
    for(i=0;i<NGPT_WIDTH;i++){
        out[i]=((x[i]-mean)*inv)*gain[i]+bias[i];
        if(!isfinite(out[i]))return 0;
    }
    return 1;
}

static float gelu(float x)
{
    const float c=0.7978845608f;
    return 0.5f*x*(1.f+tanhf(c*(x+0.044715f*x*x*x)));
}

ngpt_status ngpt_infer(const ngpt_weights *w,
                       const uint8_t *events,unsigned count,
                       ngpt_scratch *s,ngpt_decision *out)
{
    unsigned t,l,i,j,head,p,chosen,runner;
    ngpt_decision next;
    float after[NGPT_WIDTH],scores[NGPT_MODES];
    if(!w || !events || !s || !out || count==0 || count>NGPT_CONTEXT)
        return NGPT_INVALID;
    for(t=0;t<count;t++){
        if(events[t]>=NGPT_VOCAB) return NGPT_INVALID;
        for(i=0;i<NGPT_WIDTH;i++){
            s->h[t][i]=w->tok[events[t]][i]+w->pos[t][i];
            if(!isfinite(s->h[t][i])) return NGPT_NONFINITE;
        }
    }

    for(l=0;l<NGPT_LAYERS;l++){
        const ngpt_layer *b=&w->layer[l];
        for(t=0;t<count;t++){
            if(!normvec(s->h[t],b->g1,b->b1,s->norm))
                return NGPT_NONFINITE;
            matvec(NGPT_WIDTH,NGPT_WIDTH,&b->wq[0][0],s->norm,s->q[t]);
            matvec(NGPT_WIDTH,NGPT_WIDTH,&b->wk[0][0],s->norm,s->k[t]);
            matvec(NGPT_WIDTH,NGPT_WIDTH,&b->wv[0][0],s->norm,s->v[t]);
        }
        /* Causal attention: tokens may attend only to positions <= t. */
        for(t=0;t<count;t++){
            for(i=0;i<NGPT_WIDTH;i++)s->attn[i]=0.f;
            for(head=0;head<NGPT_HEADS;head++){
                float peak=-INFINITY,total=0.f;
                const unsigned offset=head*NGPT_HEAD_WIDTH;
                for(p=0;p<=t;p++){
                    float dot=0.f;
                    for(j=0;j<NGPT_HEAD_WIDTH;j++)
                        dot+=s->q[t][offset+j]*s->k[p][offset+j];
                    s->score[p]=dot/sqrtf((float)NGPT_HEAD_WIDTH);
                    if(!isfinite(s->score[p]))return NGPT_NONFINITE;
                    if(s->score[p]>peak) peak=s->score[p];
                }
                for(p=0;p<=t;p++){
                    s->score[p]=expf(s->score[p]-peak);
                    total+=s->score[p];
                }
                if(!isfinite(total) || total<=0.f)return NGPT_NONFINITE;
                for(p=0;p<=t;p++){
                    float prob=s->score[p]/total;
                    for(j=0;j<NGPT_HEAD_WIDTH;j++)
                        s->attn[offset+j]+=prob*s->v[p][offset+j];
                }
            }
            matvec(NGPT_WIDTH,NGPT_WIDTH,&b->wo[0][0],s->attn,after);
            for(i=0;i<NGPT_WIDTH;i++){
                s->h[t][i]+=after[i];
                if(!isfinite(s->h[t][i]))return NGPT_NONFINITE;
            }
            if(!normvec(s->h[t],b->g2,b->b2,s->norm))
                return NGPT_NONFINITE;
            matvec(NGPT_MLP,NGPT_WIDTH,&b->fc1[0][0],s->norm,s->ff);
            for(i=0;i<NGPT_MLP;i++){
                s->ff[i]=gelu(s->ff[i]+b->fc1b[i]);
                if(!isfinite(s->ff[i]))return NGPT_NONFINITE;
            }
            matvec(NGPT_WIDTH,NGPT_MLP,&b->fc2[0][0],s->ff,after);
            for(i=0;i<NGPT_WIDTH;i++){
                s->h[t][i]+=after[i]+b->fc2b[i];
                if(!isfinite(s->h[t][i]))return NGPT_NONFINITE;
            }
        }
    }
    if(!normvec(s->h[count-1],w->final_g,w->final_b,s->norm))
        return NGPT_NONFINITE;
    matvec(NGPT_MODES,NGPT_WIDTH,&w->mode_head[0][0],s->norm,scores);
    for(i=0;i<NGPT_MODES;i++){
        scores[i]+=w->mode_bias[i];
        if(!isfinite(scores[i]))return NGPT_NONFINITE;
    }
    chosen=0;runner=1;
    for(i=1;i<NGPT_MODES;i++){
        if(scores[i]>scores[chosen])chosen=i;
    }
    runner=(chosen==0)?1:0;
    for(i=0;i<NGPT_MODES;i++){
        if(i!=chosen && scores[i]>scores[runner])runner=i;
    }
    for(i=0;i<NGPT_MODES;i++)next.logits[i]=scores[i];
    next.mode=chosen;
    next.margin=scores[chosen]-scores[runner];
    if(!isfinite(next.margin))return NGPT_NONFINITE;
    *out=next;
    return NGPT_OK;
}

ngpt_status ngpt_governor_propose(
    const ngpt_governor *governor,
    const uint8_t *events,unsigned count,
    const hecs_funnel_envelope *observed,
    ngpt_scratch *scratch,hecs_funnel_request *out)
{
    ngpt_decision d;
    hecs_funnel_request req;
    ngpt_status st;
    if(!governor || !observed || !out || !governor->weights ||
       !isfinite(governor->min_margin) || governor->min_margin<0.f)
        return NGPT_INVALID;
    if(!governor->qualified)
        return NGPT_UNQUALIFIED;
    st=ngpt_infer(governor->weights,events,count,scratch,&d);
    if(st!=NGPT_OK)return st;
    if(d.margin<=0.f || d.margin<governor->min_margin ||
       d.mode==HECS_FUNNEL_HOLD)
        return NGPT_ABSTAIN;
    memset(&req,0,sizeof(req));
    req.kind=HECS_FUNNEL_MODE_REQUEST;
    req.observed=*observed;
    req.mode=d.mode;
    *out=req;
    return NGPT_OK;
}
