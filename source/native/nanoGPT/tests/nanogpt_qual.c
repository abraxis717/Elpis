#include "nanogpt.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static unsigned checks;
#define CHECK(x) do { checks++; if(!(x)){ \
  fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); return 1; \
} } while(0)

int main(void)
{
    static ngpt_weights w;
    static ngpt_scratch scratch;
    ngpt_governor governor;
    ngpt_decision result;
    hecs_funnel_request proposal;
    hecs_funnel_envelope observed;
    uint8_t input[2]={1,2};
    unsigned i,l;

    memset(&w,0,sizeof(w));
    memset(&scratch,0,sizeof(scratch));
    memset(&observed,0,sizeof(observed));
    memset(&proposal,0,sizeof(proposal));
    governor.weights=&w;
    governor.qualified=0;
    governor.min_margin=0.5f;
    CHECK(ngpt_governor_propose(&governor,input,2,&observed,&scratch,&proposal)==NGPT_UNQUALIFIED);
    CHECK(ngpt_infer(&w,input,2,&scratch,&result)==NGPT_OK);
    CHECK(result.mode==HECS_FUNNEL_HOLD);
    CHECK(result.margin==0.f);
    governor.qualified=1;
    CHECK(ngpt_governor_propose(&governor,input,2,&observed,&scratch,&proposal)==NGPT_ABSTAIN);

    /* A deterministic synthetic test head is not a trained policy. */
    for(l=0;l<NGPT_LAYERS;l++){
        for(i=0;i<NGPT_WIDTH;i++){
            w.layer[l].g1[i]=1.f;
            w.layer[l].g2[i]=1.f;
        }
    }
    for(i=0;i<NGPT_WIDTH;i++)w.final_g[i]=1.f;
    w.mode_bias[HECS_FUNNEL_REFINE]=3.f;
    CHECK(ngpt_governor_propose(&governor,input,2,&observed,&scratch,&proposal)==NGPT_OK);
    CHECK(proposal.kind==HECS_FUNNEL_MODE_REQUEST);
    CHECK(proposal.mode==HECS_FUNNEL_REFINE);
    CHECK(ngpt_infer(&w,input,0,&scratch,&result)==NGPT_INVALID);
    CHECK(ngpt_infer(&w,input,NGPT_CONTEXT+1,&scratch,&result)==NGPT_INVALID);
    input[1]=NGPT_VOCAB;
    CHECK(ngpt_infer(&w,input,2,&scratch,&result)==NGPT_INVALID);
    input[1]=2;
    w.mode_bias[HECS_FUNNEL_REFINE]=NAN;
    CHECK(ngpt_infer(&w,input,2,&scratch,&result)==NGPT_NONFINITE);
    w.mode_bias[HECS_FUNNEL_REFINE]=0.f;

    /* Exercise nontrivial causal attention, MLP, and finite execution. */
    w.tok[1][0]=2.f;
    w.tok[2][1]=-1.f;
    w.layer[0].wq[0][0]=1.f;
    w.layer[0].wk[0][0]=1.f;
    w.layer[0].wv[0][0]=1.f;
    w.layer[0].wo[0][0]=1.f;
    w.layer[0].fc1[0][0]=1.f;
    w.layer[0].fc2[0][0]=1.f;
    w.mode_head[HECS_FUNNEL_OBSERVE][0]=1.f;
    CHECK(ngpt_infer(&w,input,2,&scratch,&result)==NGPT_OK);
    for(i=0;i<NGPT_MODES;i++) CHECK(isfinite(result.logits[i]));
    printf("NANOGPT_QUAL=PASS CHECKS=%u WEIGHTS=%zu SCRATCH=%zu\n",
           checks,sizeof(w),sizeof(scratch));
    return 0;
}
