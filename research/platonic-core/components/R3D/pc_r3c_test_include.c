/* SPDX-License-Identifier: Apache-2.0 */
/* Diagnostic extension: unchanged R3B decisions, instrumented candidate counts. */
#include "pc_r3b_test_include.c"
#undef CHECK
#include <time.h>
#define C_EPISODES 128u
#define C_BUDGET 4096u
#define C_MAX_TRIALS (CGR_STEPS*(1u+2u*B_TRIALS))
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static uint32_t c_rng(uint32_t *s){*s=*s*1664525u+1013904223u;return *s;}
static int c_data(const b_banks *initial,const a_anchor *a,unsigned regime,unsigned epoch,int held,double *x,double *y){
    uint32_t seed=held?0x9ba7413u:0x9e3779b9u+regime*17u+(regime==3?epoch*101u:0u);
    for(unsigned i=0;i<CGR_SUPPORT;i++){
        unsigned k=i%4;double *row=x+i*CGR_INPUTS;memcpy(row,a->x+k*CGR_INPUTS,CGR_INPUTS*sizeof(double));
        /* Disjoint mixture grids: support even numerators, held-out odd. */
        unsigned n=2u*(1u+(c_rng(&seed)>>24)%7u)+(held?1u:0u);
        row[1+(k+1)%4]=(double)n/20.;
        if(regime==3)row[1+(k+2)%4]=.15;
    }
    if(cgr_predict(initial->slow,x,CGR_SUPPORT,y)!=CGR_OK)return 0;
    const double strength[4]={0.,.35,1.,.75};
    for(unsigned i=0;i<CGR_SUPPORT;i++){
        unsigned k=a->label[i%4];double v=strength[regime];
        y[i*3+k]=(1.-v)*y[i*3+k]-v*.6;
        y[i*3+1-k]=(1.-v)*y[i*3+1-k]+v*.6;
        y[i*3+2]=.35+.15*x[i*CGR_INPUTS+1];
    }return 1;
}
static int pc_r3c_parent_selftest(void){
    if(pc_r3b_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&a.n==4);b_banks initial;b_init(&initial,&a);
    for(unsigned regime=0;regime<4;regime++){
        double hx[CGR_SUPPORT*CGR_INPUTS],hy[CGR_SUPPORT*CGR_OUTPUTS],x[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS];
        CHECK(c_data(&initial,&a,regime,0,1,hx,hy));double held0=b_loss(initial.slow,hx,hy);CHECK(isfinite(held0));
        for(unsigned arm=0;arm<3;arm++){
            b_banks banks=initial;unsigned accepted=0,denied=0,stalls=0,redirected=0,scaled=0,full=0,violations=0,first_denied=0,consecutive=0,max_denied=0,budget_ep=0;
            unsigned long long trials=0,denied_trials=0,budget_trials=0;double budget_loss=held0,budget_margin=.808,margin=INFINITY,min_margin=INFINITY,cpu=0.;
            for(unsigned ep=1;ep<=C_EPISODES;ep++){
                CHECK(c_data(&initial,&a,regime,ep,0,x,y));b_banks before=banks;b_stats s={0};double pre=b_loss(banks.slow,x,y);c_trials=0;
                clock_t t0=clock();int rc=b_bound_episode(&banks,&c,g,&r,ai,bi,w,x,y,arm,&s);clock_t t1=clock();CHECK(t0!=(clock_t)-1&&t1!=(clock_t)-1&&t1>=t0);cpu+=(double)(t1-t0)/CLOCKS_PER_SEC;
                CHECK(c_trials<=C_MAX_TRIALS);trials+=c_trials;
                if(rc==PC_OK){accepted++;consecutive=0;stalls+=s.stalled;redirected+=s.projected;scaled+=s.scaled;full+=s.full;CHECK(c_trials==s.trials);if(arm){CHECK(b_loss(banks.slow,x,y)<pre-B_EPS);CHECK(s.min_margin>=B_MARGIN);}}
                else{CHECK(arm!=B_NATIVE&&rc==A_DENIED&&!memcmp(&before,&banks,sizeof before));denied++;denied_trials+=c_trials;if(!first_denied)first_denied=ep;consecutive++;if(consecutive>max_denied)max_denied=consecutive;}
                CHECK(b_eval(banks.slow,&a,&margin));double fm;CHECK(b_eval(banks.fast,&a,&fm));min_margin=fmin(min_margin,fmin(margin,fm));if(margin<B_MARGIN||fm<B_MARGIN)violations++;if(arm)CHECK(margin>=B_MARGIN&&fm>=B_MARGIN);
                if(arm&&trials<=C_BUDGET){budget_ep=ep;budget_trials=trials;budget_loss=b_loss(banks.slow,hx,hy);budget_margin=margin;}
                if(ep==1||ep==16||ep==64||ep==C_EPISODES){double held=b_loss(banks.slow,hx,hy);CHECK(isfinite(held));printf("CURVE REGIME=%u ARM=%u EP=%u HELD_MSE=%.9g MARGIN=%.9g TRIALS=%llu ACCEPTED=%u DENIED=%u\n",regime,arm,ep,held,margin,trials,accepted,denied);}
            }
            CHECK(accepted+denied==C_EPISODES);double held=b_loss(banks.slow,hx,hy);CHECK(isfinite(held));
            printf("BENCH REGIME=%u ARM=%u HELD0=%.9g HELD=%.9g MARGIN=%.9g MIN_COMMITTED=%.9g VIOLATIONS=%u ACCEPTED=%u DENIED=%u FIRST_DENIED=%u MAX_DENIAL_RUN=%u FULL=%u SCALED=%u PROJECTED=%u ACCEPTED_STALLS=%u TRIALS=%llu DENIED_TRIALS=%llu CPU_MS=%.3f\n",regime,arm,held0,held,margin,min_margin,violations,accepted,denied,first_denied,max_denied,full,scaled,redirected,stalls,trials,denied_trials,cpu*1000.);
            if(arm)printf("BUDGET REGIME=%u ARM=%u CAP=%u EP=%u TRIALS=%llu HELD=%.9g MARGIN=%.9g\n",regime,arm,C_BUDGET,budget_ep,budget_trials,budget_loss,budget_margin);
        }
    }
    printf("PC_R3C_SELFTEST=PASS CHECKS=%u REGIMES=4 ARMS=3 EPISODES_PER_ARM=128 MAX_TRIALS_PER_EPISODE=%u\n",checks,C_MAX_TRIALS);puts("AUTHORITY=NONE ALGORITHM=R3B_UNCHANGED_INSTRUMENTED HELDOUT=DISJOINT_SYNTHETIC_MIXTURES BUDGET=COMPLETED_EPISODE_PREFIX CPU_TIME=DIAGNOSTIC");result=0;
done:gd_destroy(g);return result;
}
