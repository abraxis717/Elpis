/* SPDX-License-Identifier: Apache-2.0 */
/* Private-bank nonlinear endpoint correction experiment. No production authority. */
#include "pc_r3c_test_include.c"
#undef CHECK
#define D_SWEEPS 4u
#define D_BUFFER 1e-6
#define D_MAX_TRIALS (CGR_STEPS*(1u+D_SWEEPS+2u*B_TRIALS))
typedef struct { unsigned jac, endpoint, fallback; } d_stats;
/* Native evaluation remains decisive. A bounded endpoint correction is a
 * heuristic, not a proof of global feasibility or an optimal projection. */
static int d_endpoint(const double *w,const double *p,const a_anchor *a,const double *x,const double *y,double loss,double *out,b_stats *s,d_stats *ds){
    double v[CGR_PARAMS],raw[CGR_PARAMS];memcpy(v,p,sizeof v);
    for(unsigned i=0;i<CGR_PARAMS;i++)raw[i]=p[i]-w[i];
    double bound=4.*b_dot(raw,raw);if(!isfinite(bound)||bound<=0.)return 0;
    for(unsigned t=0;t<D_SWEEPS;t++){
        double j[4][CGR_PARAMS],slack[4],d[CGR_PARAMS]={0};ds->jac++;
        if(!b_jac(v,a,j,slack))return 0;
        double gram[4][4],need[4];for(unsigned r=0;r<a->n;r++){need[r]=D_BUFFER-slack[r];for(unsigned k=0;k<a->n;k++)gram[r][k]=b_dot(j[r],j[k]);}
        int found=0;
        for(unsigned mask=0;mask<(1u<<a->n)&&!found;mask++){
            unsigned ids[4],n=0;for(unsigned r=0;r<a->n;r++)if(mask&(1u<<r))ids[n++]=r;
            double mat[4][5]={{0}},lambda[4]={0};int valid=1;
            for(unsigned r=0;r<n;r++){for(unsigned k=0;k<n;k++)mat[r][k]=gram[ids[r]][ids[k]];mat[r][n]=need[ids[r]];}
            for(unsigned k=0;k<n;k++){
                unsigned pivot=k;for(unsigned r=k+1;r<n;r++)if(fabs(mat[r][k])>fabs(mat[pivot][k]))pivot=r;
                if(!isfinite(mat[pivot][k])||fabs(mat[pivot][k])<1e-14){valid=0;break;}
                for(unsigned q=k;q<=n;q++){double tmp=mat[k][q];mat[k][q]=mat[pivot][q];mat[pivot][q]=tmp;}
                double f=mat[k][k];for(unsigned q=k;q<=n;q++)mat[k][q]/=f;
                for(unsigned r=0;r<n;r++)if(r!=k){f=mat[r][k];for(unsigned q=k;q<=n;q++)mat[r][q]-=f*mat[k][q];}
            }
            if(!valid)continue;
            for(unsigned r=0;r<n;r++){lambda[ids[r]]=mat[r][n];if(!isfinite(mat[r][n])||mat[r][n]<-1e-12)valid=0;}
            for(unsigned r=0;r<a->n;r++){double sum=0.;for(unsigned k=0;k<a->n;k++)sum+=gram[r][k]*lambda[k];if(!isfinite(sum)||sum<need[r]-1e-10)valid=0;}
            if(!valid)continue;
            for(unsigned r=0;r<a->n;r++)for(unsigned i=0;i<CGR_PARAMS;i++)d[i]+=lambda[r]*j[r][i];
            found=1;
        }
        if(!found)return 0;
        double displacement[CGR_PARAMS];for(unsigned i=0;i<CGR_PARAMS;i++){v[i]+=d[i];displacement[i]=v[i]-w[i];}
        double norm=b_dot(displacement,displacement);if(!isfinite(norm)||norm>bound)return 0;
        s->trials++;c_trials++;double margin;
        if(b_eval(v,a,&margin)&&margin>=B_MARGIN){double l=b_loss(v,x,y);if(isfinite(l)&&l<loss-B_EPS){memcpy(out,v,sizeof v);return 1;}return 0;}
    }return 0;
}
static int d_episode(b_banks *banks,const a_anchor *a,const double *x,const double *y,b_stats *report,d_stats *ds){
    if(!banks||!a||!x||!y||!report||!ds||!a->n||a->n>4||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==0&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    b_banks z=*banks;b_stats s={.min_margin=INFINITY};double m;
    if(!b_eval(z.slow,a,&m)||m<B_MARGIN)return A_DENIED;
    s.min_margin=m;if(!b_eval(z.fast,a,&m)||m<B_MARGIN)return A_DENIED;s.min_margin=fmin(s.min_margin,m);
    double start=b_loss(z.slow,x,y);if(!isfinite(start))return A_NATIVE;
    for(unsigned t=0;t<CGR_STEPS;t++){
        double p[CGR_PARAMS],d[CGR_PARAMS],loss=b_loss(z.fast,x,y);if(!isfinite(loss)||cgr_step(z.fast,x,y,CGR_SUPPORT,p)!=CGR_OK)return A_NATIVE;
        s.trials++;c_trials++;
        if(b_eval(p,a,&m)&&m>=B_MARGIN){double l=b_loss(p,x,y);if(isfinite(l)&&l<loss-B_EPS){memcpy(z.fast,p,sizeof p);s.full++;s.min_margin=fmin(s.min_margin,m);continue;}}
        double corrected[CGR_PARAMS];
        if(d_endpoint(z.fast,p,a,x,y,loss,corrected,&s,ds)){memcpy(z.fast,corrected,sizeof corrected);s.projected++;ds->endpoint++;}
        else{
            ds->fallback++;for(unsigned i=0;i<CGR_PARAMS;i++)d[i]=p[i]-z.fast[i];
            double scale[CGR_PARAMS],proj[CGR_PARAMS];int ok1=b_candidate(z.fast,d,a,x,y,loss,scale,&s),ok2=0;
            ds->jac++;if(b_direction(z.fast,a,d))ok2=b_candidate(z.fast,d,a,x,y,loss,proj,&s);
            if(ok2&&(!ok1||b_loss(proj,x,y)<b_loss(scale,x,y))){memcpy(z.fast,proj,sizeof proj);s.projected++;}
            else if(ok1){memcpy(z.fast,scale,sizeof scale);s.scaled++;}
            else{s.stalled++;break;}
        }
        if(!b_eval(z.fast,a,&m)||m<B_MARGIN)return A_DENIED;
        s.min_margin=fmin(s.min_margin,m);
    }
    double next[CGR_PARAMS];if(cgr_interpolate(z.slow,z.fast,next)!=CGR_OK)return A_NATIVE;
    if(!b_eval(next,a,&m)||m<B_MARGIN)return A_DENIED;
    s.min_margin=fmin(s.min_margin,m);double l=b_loss(next,x,y);if(!isfinite(l)||!(l<start-B_EPS))return A_DENIED;
    memcpy(z.slow,next,sizeof next);memcpy(z.fast,next,sizeof next);*banks=z;*report=s;return PC_OK;
}
static int d_bound(b_banks *banks,const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,const double *x,const double *y,b_stats *s,d_stats *ds){
    a_anchor a;int rc=a_derive(c,g,r,src,dst,witness,&a);if(rc)return rc;return d_episode(banks,&a,x,y,s,ds);
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r3d_parent_selftest(void){
    if(pc_r3c_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&a.n==4);b_banks initial;b_init(&initial,&a);
    /* Refusal is atomic; binding must be revalidated for every episode. */
    {
        double x[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS];b_stats st={0};d_stats ds={0};b_banks z=initial;
        CHECK(c_data(&initial,&a,2,1,0,x,y));double save=y[0];y[0]=NAN;
        CHECK(d_bound(&z,&c,g,&r,ai,bi,w,x,y,&st,&ds)==A_BAD&&!memcmp(&z,&initial,sizeof z));y[0]=save;
        c.witness[w].provenance[0]^=1;CHECK(d_bound(&z,&c,g,&r,ai,bi,w,x,y,&st,&ds)==P_LINEAGE&&!memcmp(&z,&initial,sizeof z));c.witness[w].provenance[0]^=1;
        r.placements[ai].vertex[0]=4;CHECK(d_bound(&z,&c,g,&r,ai,bi,w,x,y,&st,&ds)==R_GEOMETRY&&!memcmp(&z,&initial,sizeof z));r.placements[ai].vertex[0]=0;
        CHECK(cgr_predict(z.slow,x,CGR_SUPPORT,y)==CGR_OK);c_trials=0;
        CHECK(d_bound(&z,&c,g,&r,ai,bi,w,x,y,&st,&ds)==A_DENIED&&!memcmp(&z,&initial,sizeof z));CHECK(ds.fallback>0&&c_trials<=D_MAX_TRIALS);
        b_banks bad={0},saved=bad;CHECK(d_episode(&bad,&a,x,y,&st,&ds)==A_DENIED&&!memcmp(&bad,&saved,sizeof bad));
    }
    for(unsigned regime=0;regime<4;regime++){
        double hx[CGR_SUPPORT*CGR_INPUTS],hy[CGR_SUPPORT*CGR_OUTPUTS],x[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS];
        CHECK(c_data(&initial,&a,regime,0,1,hx,hy));double held0=b_loss(initial.slow,hx,hy);CHECK(isfinite(held0));
        b_banks reference=initial;double ref_held=0.;unsigned long long ref_trials=0;
        for(unsigned arm=2;arm<4;arm++){
            b_banks banks=initial;unsigned accepted=0,denied=0,stalls=0,redirected=0,scaled=0,full=0,violations=0,first_denied=0,consecutive=0,max_denied=0,budget_ep=0;
            unsigned long long jac=0,endpoint=0,fallback=0,trials=0,denied_trials=0,budget_trials=0;double budget_loss=held0,budget_margin=.808,margin=INFINITY,min_margin=INFINITY,cpu=0.;
            for(unsigned ep=1;ep<=C_EPISODES;ep++){
                CHECK(c_data(&initial,&a,regime,ep,0,x,y));b_banks before=banks;b_stats s={0};double pre=b_loss(banks.slow,x,y);c_trials=0;d_stats ds={0};
                clock_t t0=clock();int rc=arm==3?d_bound(&banks,&c,g,&r,ai,bi,w,x,y,&s,&ds):b_bound_episode(&banks,&c,g,&r,ai,bi,w,x,y,arm,&s);clock_t t1=clock();CHECK(t0!=(clock_t)-1&&t1!=(clock_t)-1&&t1>=t0);cpu+=(double)(t1-t0)/CLOCKS_PER_SEC;
                CHECK(c_trials<=D_MAX_TRIALS);trials+=c_trials;jac+=ds.jac;endpoint+=ds.endpoint;fallback+=ds.fallback;
                if(rc==PC_OK){accepted++;consecutive=0;stalls+=s.stalled;redirected+=s.projected;scaled+=s.scaled;full+=s.full;CHECK(c_trials==s.trials);if(arm){CHECK(b_loss(banks.slow,x,y)<pre-B_EPS);CHECK(s.min_margin>=B_MARGIN);}}
                else{CHECK(arm!=B_NATIVE&&rc==A_DENIED&&!memcmp(&before,&banks,sizeof before));denied++;denied_trials+=c_trials;if(!first_denied)first_denied=ep;consecutive++;if(consecutive>max_denied)max_denied=consecutive;}
                CHECK(b_eval(banks.slow,&a,&margin));double fm;CHECK(b_eval(banks.fast,&a,&fm));min_margin=fmin(min_margin,fmin(margin,fm));if(margin<B_MARGIN||fm<B_MARGIN)violations++;if(arm)CHECK(margin>=B_MARGIN&&fm>=B_MARGIN);
                if(arm&&trials<=C_BUDGET){budget_ep=ep;budget_trials=trials;budget_loss=b_loss(banks.slow,hx,hy);budget_margin=margin;}
                if(ep==1||ep==16||ep==64||ep==C_EPISODES){double held=b_loss(banks.slow,hx,hy);CHECK(isfinite(held));printf("D_CURVE REGIME=%u ARM=%u EP=%u HELD_MSE=%.9g MARGIN=%.9g TRIALS=%llu ACCEPTED=%u DENIED=%u\n",regime,arm,ep,held,margin,trials,accepted,denied);}
            }
            CHECK(accepted+denied==C_EPISODES);double held=b_loss(banks.slow,hx,hy);CHECK(isfinite(held));
            CHECK(accepted==C_EPISODES&&violations==0);
            if(arm==2){reference=banks;ref_held=held;ref_trials=trials;}
            else if(regime==0){CHECK(!memcmp(&reference,&banks,sizeof banks)&&trials==ref_trials&&jac==0&&endpoint==0&&fallback==0);}
            else {CHECK(held<=ref_held*1.01&&trials<=ref_trials/2&&endpoint>0);}
            printf("D_BENCH REGIME=%u ARM=%u HELD0=%.9g HELD=%.9g MARGIN=%.9g MIN_COMMITTED=%.9g VIOLATIONS=%u ACCEPTED=%u DENIED=%u FIRST_DENIED=%u MAX_DENIAL_RUN=%u FULL=%u SCALED=%u PROJECTED=%u ACCEPTED_STALLS=%u TRIALS=%llu DENIED_TRIALS=%llu D_JAC=%llu ENDPOINT=%llu FALLBACK=%llu CPU_MS=%.3f\n",regime,arm,held0,held,margin,min_margin,violations,accepted,denied,first_denied,max_denied,full,scaled,redirected,stalls,trials,denied_trials,jac,endpoint,fallback,cpu*1000.);
            if(arm)printf("D_BUDGET REGIME=%u ARM=%u CAP=%u EP=%u TRIALS=%llu HELD=%.9g MARGIN=%.9g\n",regime,arm,C_BUDGET,budget_ep,budget_trials,budget_loss,budget_margin);
        }
    }
    printf("PC_R3D_SELFTEST=PASS CHECKS=%u REGIMES=4 ARMS=2 EPISODES_PER_ARM=128 MAX_TRIALS_PER_EPISODE=%u\n",checks,D_MAX_TRIALS);puts("AUTHORITY=NONE ALGORITHM=BOUNDED_NONLINEAR_ENDPOINT_WITH_R3B_FALLBACK HELDOUT=DISJOINT_SYNTHETIC_MIXTURES BUDGET=COMPLETED_EPISODE_PREFIX CPU_TIME=DIAGNOSTIC");result=0;
done:gd_destroy(g);return result;
}
