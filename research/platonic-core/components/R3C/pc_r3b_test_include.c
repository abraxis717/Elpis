/* SPDX-License-Identifier: Apache-2.0 */
/* Private bank experiment: no cgr_cell mutation or native commit authority. */
#include "pc_r3_test_include.c"
#undef CHECK
#define B_MARGIN 0.7
#define B_SWEEPS 12u
#define B_TRIALS 20u
#define B_EPS 1e-12
/* Three arms: original, scalar backtracking, projected direction + backtracking. */
enum { B_NATIVE=0,B_SCALE=1,B_PROJECT=2 };
typedef struct { double slow[CGR_PARAMS],fast[CGR_PARAMS]; } b_banks;
typedef struct { unsigned full,scaled,projected,stalled, trials; double min_margin; } b_stats;
static int b_eval(const double *w,const a_anchor *a,double *m){
    double y[4*CGR_OUTPUTS];
    if(!a||!m||!a->n||a->n>4||cgr_predict(w,a->x,a->n,y)!=CGR_OK)return 0;
    *m=INFINITY;
    for(unsigned i=0;i<a->n;i++){
        unsigned k=a->label[i];if(k>=2)return 0;
        double d=y[i*CGR_OUTPUTS+k]-y[i*CGR_OUTPUTS+1-k];if(!isfinite(d))return 0;
        *m=fmin(*m,d);
    }return 1;
}
static double b_loss(const double *w,const double *x,const double *y){
    double p[CGR_SUPPORT*CGR_OUTPUTS],s=0.;if(cgr_predict(w,x,CGR_SUPPORT,p)!=CGR_OK)return INFINITY;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++){double d=p[i]-y[i];s+=d*d;}return s/(CGR_SUPPORT*CGR_OUTPUTS);
}
/* Exact analytic derivative of the native cubic output margin, evaluated at w. */
static int b_jac(const double *w,const a_anchor *a,double j[4][CGR_PARAMS],double slack[4]){
    double y[4*CGR_OUTPUTS];if(cgr_predict(w,a->x,a->n,y)!=CGR_OK)return 0;
    memset(j,0,4*CGR_PARAMS*sizeof(double));
    for(unsigned r=0;r<a->n;r++){
        unsigned k=a->label[r];if(k>=2)return 0;
        slack[r]=y[r*CGR_OUTPUTS+k]-y[r*CGR_OUTPUTS+1-k]-B_MARGIN;
        for(unsigned o=0;o<2;o++)for(unsigned i=0;i<CGR_MICRO;i++){
            double z=0.;for(unsigned q=0;q<CGR_INPUTS;q++)z+=a->x[r*CGR_INPUTS+q]*w[(o*CGR_INPUTS+q)*CGR_MICRO+i];
            double v=(o==k?1.:-1.)*(.5+z+1.5*z*z);
            for(unsigned q=0;q<CGR_INPUTS;q++){double d=v*a->x[r*CGR_INPUTS+q];if(!isfinite(d))return 0;j[r][(o*CGR_INPUTS+q)*CGR_MICRO+i]=d;}
        }
    }return 1;
}
static double b_dot(const double *a,const double *b){double s=0.;for(unsigned i=0;i<CGR_PARAMS;i++)s+=a[i]*b[i];return s;}
/* Cyclic half-space corrections, not a claim of exact Euclidean projection.
 * Require J*d >= -slack, with a tiny inward buffer near the boundary.
 * Exact nonlinear evaluation below is the final authority for this experiment. */
static int b_direction(const double *w,const a_anchor *a,double *d){
    double j[4][CGR_PARAMS],slack[4];if(!b_jac(w,a,j,slack))return 0;
    for(unsigned t=0;t<B_SWEEPS;t++)for(unsigned r=0;r<a->n;r++){
        double n=b_dot(j[r],j[r]),v=b_dot(j[r],d),bound=-slack[r]+1e-8;
        if(!isfinite(n)||!isfinite(v)||!isfinite(bound))return 0;
        if(v<bound){if(n<1e-24)return 0;double s=(bound-v)/n;for(unsigned i=0;i<CGR_PARAMS;i++)d[i]+=s*j[r][i];}
    }
    return isfinite(b_dot(d,d));
}
static unsigned long long c_trials;
static int b_candidate(const double *w,const double *d,const a_anchor *a,const double *x,const double *y,double loss,double *out,b_stats *s){
    for(unsigned t=0;t<B_TRIALS;t++){
        double v[CGR_PARAMS],m,alpha=ldexp(1.,-(int)t);for(unsigned i=0;i<CGR_PARAMS;i++)v[i]=w[i]+alpha*d[i];s->trials++;c_trials++;
        if(!b_eval(v,a,&m)||m<B_MARGIN)continue;
        double l=b_loss(v,x,y);if(!isfinite(l)||!(l<loss-B_EPS))continue;
        memcpy(out,v,sizeof v);return 1;
    }return 0;
}
/* Atomic publish of private arrays only. No native cell creation or commit.
 * Full native proposal kept byte-for-byte when admissible and loss-decreasing.
 * A stalled iteration is not represented as a native accepted step. */
static int b_episode(b_banks *banks,const a_anchor *a,const double *x,const double *y,unsigned mode,b_stats *report){
    if(!banks||!a||!x||!y||!report||mode>B_PROJECT||!a->n||a->n>4||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==0&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    b_banks z=*banks;b_stats s={.min_margin=INFINITY};double m;
    if(mode!=B_NATIVE){if(!b_eval(z.slow,a,&m)||m<B_MARGIN)return A_DENIED;s.min_margin=m;if(!b_eval(z.fast,a,&m)||m<B_MARGIN)return A_DENIED;s.min_margin=fmin(s.min_margin,m);}
    double start=b_loss(z.slow,x,y);if(!isfinite(start))return A_NATIVE;
    for(unsigned t=0;t<CGR_STEPS;t++){
        double p[CGR_PARAMS],d[CGR_PARAMS],loss=b_loss(z.fast,x,y);if(!isfinite(loss)||cgr_step(z.fast,x,y,CGR_SUPPORT,p)!=CGR_OK)return A_NATIVE;
        if(mode==B_NATIVE){memcpy(z.fast,p,sizeof p);s.full++;continue;}
        double l=b_loss(p,x,y);s.trials++;c_trials++;
        if(b_eval(p,a,&m)&&m>=B_MARGIN&&isfinite(l)&&l<loss-B_EPS){memcpy(z.fast,p,sizeof p);s.full++;s.min_margin=fmin(s.min_margin,m);continue;}
        for(unsigned i=0;i<CGR_PARAMS;i++)d[i]=p[i]-z.fast[i];
        /* Compare candidate families at identical starting point; choose lower loss. */
        double scale[CGR_PARAMS],proj[CGR_PARAMS];int ok1=b_candidate(z.fast,d,a,x,y,loss,scale,&s),ok2=0;
        if(mode==B_PROJECT&&b_direction(z.fast,a,d))ok2=b_candidate(z.fast,d,a,x,y,loss,proj,&s);
        if(ok2&&(!ok1||b_loss(proj,x,y)<b_loss(scale,x,y))){memcpy(z.fast,proj,sizeof proj);s.projected++;}
        else if(ok1){memcpy(z.fast,scale,sizeof scale);s.scaled++;}
        else{s.stalled++;break;}
        if(!b_eval(z.fast,a,&m)||m<B_MARGIN)return A_DENIED;
        s.min_margin=fmin(s.min_margin,m);
    }
    double next[CGR_PARAMS];if(cgr_interpolate(z.slow,z.fast,next)!=CGR_OK)return A_NATIVE;
    if(mode!=B_NATIVE){if(!b_eval(next,a,&m)||m<B_MARGIN)return A_DENIED;s.min_margin=fmin(s.min_margin,m);double l=b_loss(next,x,y);if(!isfinite(l)||!(l<start-B_EPS))return A_DENIED;}
    memcpy(z.slow,next,sizeof next);memcpy(z.fast,next,sizeof next);*banks=z;*report=s;return PC_OK;
}
/* Re-derive trusted finite anchors at each episode boundary. */
static int b_bound_episode(b_banks *banks,const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,const double *x,const double *y,unsigned mode,b_stats *report){
    a_anchor a;int rc=a_derive(c,g,r,src,dst,witness,&a);if(rc)return rc;
    return b_episode(banks,&a,x,y,mode,report);
}
static void b_init(b_banks *b,const a_anchor *a){memset(b,0,sizeof *b);for(unsigned i=0;i<a->n;i++)for(unsigned m=0;m<CGR_MICRO;m++){b->slow[(a->label[i]*CGR_INPUTS+1+i)*CGR_MICRO+m]=.1;b->slow[((1-a->label[i])*CGR_INPUTS+1+i)*CGR_MICRO+m]=-.1;}memcpy(b->fast,b->slow,sizeof b->slow);}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r3b_parent_selftest(void){
    if(pc_r3_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};cgr_cell *native=NULL;
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&a.n==4);
    b_banks initial;b_init(&initial,&a);double x[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS],p[4*CGR_OUTPUTS],m;
    CHECK(cgr_predict(initial.slow,a.x,a.n,p)==CGR_OK);
    /* Finite difference check of every analytic Jacobian coefficient. */
    double j[4][CGR_PARAMS],slack[4];CHECK(b_jac(initial.slow,&a,j,slack));
    for(unsigned k=0;k<CGR_PARAMS;k++){double u[CGR_PARAMS],v[CGR_PARAMS],pu[4*CGR_OUTPUTS],pv[4*CGR_OUTPUTS];memcpy(u,initial.slow,sizeof u);memcpy(v,u,sizeof v);u[k]+=1e-6;v[k]-=1e-6;CHECK(cgr_predict(u,a.x,a.n,pu)==CGR_OK&&cgr_predict(v,a.x,a.n,pv)==CGR_OK);for(unsigned i=0;i<a.n;i++){unsigned o=a.label[i];double fd=((pu[i*3+o]-pu[i*3+1-o])-(pv[i*3+o]-pv[i*3+1-o]))/2e-6;CHECK(fabs(fd-j[i][k])<1e-8);}}
    for(unsigned i=0;i<CGR_SUPPORT;i++){unsigned k=i%4;memcpy(x+i*CGR_INPUTS,a.x+k*CGR_INPUTS,CGR_INPUTS*sizeof(double));for(unsigned o=0;o<3;o++)y[i*3+o]=o==2?.4:p[k*3+o];}
    b_banks benign=initial;b_stats bs={0};CHECK(b_bound_episode(&benign,&c,g,&r,ai,bi,w,x,y,B_PROJECT,&bs)==PC_OK&&bs.full==CGR_STEPS);CHECK(cgr_create(initial.slow,&native)==CGR_OK&&a_plain(native,1,x,y));double bank[CGR_PARAMS];CHECK(cgr_copy_bank(native,CGR_SLOW,bank)==CGR_OK&&!memcmp(bank,benign.slow,sizeof bank));CHECK(cgr_copy_bank(native,CGR_FAST,bank)==CGR_OK&&!memcmp(bank,benign.fast,sizeof bank));
    /* Mixed conflict: same anchors, incompatible class margin targets plus useful third output. */
    for(unsigned i=0;i<CGR_SUPPORT;i++)for(unsigned o=0;o<3;o++)y[i*3+o]=o==2?.4:o==a.label[i%4]?-1.:1.;
    b_banks arms[3]={initial,initial,initial};b_stats s[3]={{0}};double loss0=b_loss(initial.slow,x,y),loss[3],margin[3];
    for(unsigned k=0;k<3;k++){CHECK(b_bound_episode(&arms[k],&c,g,&r,ai,bi,w,x,y,k,&s[k])==PC_OK);CHECK(b_eval(arms[k].slow,&a,&margin[k]));loss[k]=b_loss(arms[k].slow,x,y);CHECK(loss[k]<loss0);printf("ARM=%u LOSS0=%.9g LOSS=%.9g MARGIN=%.9g FULL=%u SCALED=%u PROJECTED=%u STALLED=%u TRIALS=%u\n",k,loss0,loss[k],margin[k],s[k].full,s[k].scaled,s[k].projected,s[k].stalled,s[k].trials);}
    CHECK(margin[0]<B_MARGIN&&margin[1]>=B_MARGIN&&margin[2]>=B_MARGIN);CHECK(s[2].projected>0&&loss[2]<loss[1]);
    /* Multiple episodes, shared protected outputs on off-anchor mixtures. */
    for(unsigned i=0;i<CGR_SUPPORT;i++){unsigned k=i%4;double *row=x+i*CGR_INPUTS;memcpy(row,a.x+k*CGR_INPUTS,CGR_INPUTS*sizeof(double));row[1+(k+1)%4]=.35;for(unsigned o=0;o<3;o++)y[i*3+o]=o==2?.4:o==a.label[k]?-.6:.6;}
    b_banks repeated[2]={arms[2],arms[2]};double l0=b_loss(arms[2].slow,x,y);
    for(unsigned arm=0;arm<2;arm++){
        unsigned accepted=0,denied=0;
        for(unsigned t=0;t<16;t++){b_banks before=repeated[arm];double prev=b_loss(before.slow,x,y);int rc=b_bound_episode(&repeated[arm],&c,g,&r,ai,bi,w,x,y,arm?B_PROJECT:B_SCALE,&bs);if(rc==PC_OK){accepted++;CHECK(b_loss(repeated[arm].slow,x,y)<prev-B_EPS);CHECK(b_eval(repeated[arm].slow,&a,&m)&&m>=B_MARGIN);CHECK(b_eval(repeated[arm].fast,&a,&m)&&m>=B_MARGIN);}else{denied++;CHECK(rc==A_DENIED&&!memcmp(&before,&repeated[arm],sizeof before));}}
        CHECK(accepted>0&&b_loss(repeated[arm].slow,x,y)<l0);CHECK(b_eval(repeated[arm].slow,&a,&m));printf("SHARED_OUTPUT_ARM=%u EPISODES=16 ACCEPTED=%u DENIED=%u LOSS0=%.9g LOSS=%.9g MARGIN=%.9g\n",arm+1,accepted,denied,l0,b_loss(repeated[arm].slow,x,y),m);
    }
    arms[2]=repeated[1];
    b_banks invalid={0},snapshot=invalid;CHECK(b_episode(&invalid,&a,x,y,B_PROJECT,&bs)==A_DENIED&&!memcmp(&invalid,&snapshot,sizeof invalid));snapshot=arms[2];double save=y[0];y[0]=NAN;CHECK(b_bound_episode(&arms[2],&c,g,&r,ai,bi,w,x,y,B_PROJECT,&bs)==A_BAD&&!memcmp(&arms[2],&snapshot,sizeof snapshot));y[0]=save;
    c.witness[w].provenance[0]^=1;CHECK(b_bound_episode(&arms[2],&c,g,&r,ai,bi,w,x,y,B_PROJECT,&bs)==P_LINEAGE&&!memcmp(&arms[2],&snapshot,sizeof snapshot));c.witness[w].provenance[0]^=1;
    r.placements[ai].vertex[0]=4;CHECK(b_bound_episode(&arms[2],&c,g,&r,ai,bi,w,x,y,B_PROJECT,&bs)==R_GEOMETRY&&!memcmp(&arms[2],&snapshot,sizeof snapshot));r.placements[ai].vertex[0]=0;
    /* Exact optimum: no useful update; deny with no bank mutation. */
    CHECK(cgr_predict(arms[2].slow,x,CGR_SUPPORT,y)==CGR_OK);CHECK(b_bound_episode(&arms[2],&c,g,&r,ai,bi,w,x,y,B_PROJECT,&bs)==A_DENIED&&!memcmp(&arms[2],&snapshot,sizeof snapshot));
    printf("PC_R3B_SELFTEST=PASS CHECKS=%u BANK_BYTES=%zu\n",checks,sizeof(b_banks));puts("AUTHORITY=NONE DOMAIN=FINITE_ANCHORS_ONLY UPDATE=PRIVATE_BANK_EXPERIMENT JACOBIAN=PASS BENIGN_NATIVE_PARITY=PASS");result=0;
done:cgr_destroy(native);gd_destroy(g);return result;
}
