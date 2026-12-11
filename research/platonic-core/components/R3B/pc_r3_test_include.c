/* SPDX-License-Identifier: Apache-2.0 */
/* DEV private-cell experiment. No production authorization or transaction API. */
#include "pc_r2_test_include.c"
#undef CHECK
#include "elpis/cgc_r97w.h"
#include <math.h>
#include <fenv.h>

enum { A_DENIED=40, A_NATIVE=41, A_BAD=42 };
typedef struct { unsigned n; double x[4*CGR_INPUTS]; uint8_t label[4]; } a_anchor;
typedef struct { unsigned stage, accepted_steps; double minimum_margin; } a_report;
/* Derive anchors from an exact, replayed, geometrically bound witness.
 * Synthetic coding: bias + one-hot source element, binary destination class.
 * This verifies ONLY finite anchor classification, not a global invariant. */
static int a_derive(const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,a_anchor *out){
    if(!out)return A_BAD;
    r_projection p;int rc=r_project(c,g,r,src,dst,witness,&p);if(rc)return rc;
    const p_witness *w=&c->witness[witness];
    if(!p_same(w->policy,(p_policy){PC_LAWS,M_UNITAL})||p.count>4||r->placements[dst].interpretation.n!=2)return A_BAD;
    a_anchor a={.n=p.count};
    for(unsigned i=0;i<a.n;i++){
        a.x[i*CGR_INPUTS]=1.;a.x[i*CGR_INPUTS+1+i]=1.;
        a.label[i]=w->arrow.map[i];
        if(a.label[i]>=2||p.pairs[i].to!=r->placements[dst].vertex[a.label[i]])return A_BAD;
    }*out=a;return PC_OK;
}
static int a_gate(const cgr_cell *cell,cgr_bank bank,const a_anchor *a,double *margin){
    double w[CGR_PARAMS],y[4*CGR_OUTPUTS];
    if(!a||!margin||!a->n||a->n>4)return A_BAD;
    if(cgr_copy_bank(cell,bank,w)!=CGR_OK||cgr_predict(w,a->x,a->n,y)!=CGR_OK)return A_NATIVE;
    double m=INFINITY;
    for(unsigned i=0;i<a->n;i++){
        unsigned k=a->label[i];if(k>=2)return A_BAD;
        double d=y[i*CGR_OUTPUTS+k]-y[i*CGR_OUTPUTS+1-k];if(!isfinite(d))return A_NATIVE;
        if(d<m)m=d;
    }
    *margin=m;return m>=0.7?PC_OK:A_DENIED;
}
/* Caller exclusively owns this PRIVATE cell. No production use.
 * A failed step rolls back all earlier accepted steps. No retry or step rewrite.
 * Check both committed banks, every fast proposal, consolidated slow and reset fast. */
static int a_episode(cgr_cell *cell,const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,uint64_t obs,const double *x,const double *y,a_report *report){
    if(!cell||!x||!y||!report||!obs||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==0&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    a_anchor a;int rc=a_derive(c,g,r,src,dst,witness,&a);if(rc)return rc;
    cgr_info info;if(cgr_inspect(cell,&info)!=CGR_OK||info.active)return A_BAD;
    a_report z={.minimum_margin=INFINITY};double m;
    for(unsigned b=0;b<2;b++){
        rc=a_gate(cell,b?CGR_FAST:CGR_SLOW,&a,&m);if(rc){z.stage=1;if(rc==A_DENIED)z.minimum_margin=m;*report=z;return rc;}
        z.minimum_margin=fmin(z.minimum_margin,m);
    }
    if(cgr_begin(cell)!=CGR_OK)return A_NATIVE;
#define NATIVE(expr) do{if((expr)!=CGR_OK){rc=A_NATIVE;goto abort;}}while(0)
#define GATE(bank) do{rc=a_gate(cell,bank,&a,&m);if(rc==PC_OK||rc==A_DENIED)z.minimum_margin=fmin(z.minimum_margin,m);if(rc)goto abort;}while(0)
    z.stage=2;NATIVE(cgr_observe(cell,obs,x,y));
    for(unsigned i=0;i<CGR_STEPS;i++){
        z.stage=3;NATIVE(cgr_propose_update(cell));GATE(CGR_PROPOSAL);NATIVE(cgr_learn(cell));z.accepted_steps++;
    }
    z.stage=4;NATIVE(cgr_consolidate(cell));GATE(CGR_STAGED_SLOW);
    z.stage=5;NATIVE(cgr_reset_fast(cell));GATE(CGR_STAGED_FAST);
    z.stage=6;NATIVE(cgr_commit(cell));*report=z;return PC_OK;
abort:
    if(cgr_abort(cell)!=CGR_OK)rc=A_NATIVE;
    *report=z;return rc;
#undef NATIVE
#undef GATE
}
static int a_plain(cgr_cell *c,uint64_t obs,const double *x,const double *y){
    if(cgr_begin(c)!=CGR_OK)return 0;
    if(cgr_observe(c,obs,x,y)!=CGR_OK)goto fail;
    for(unsigned i=0;i<CGR_STEPS;i++)if(cgr_propose_update(c)!=CGR_OK||cgr_learn(c)!=CGR_OK)goto fail;
    if(cgr_consolidate(c)!=CGR_OK||cgr_reset_fast(c)!=CGR_OK||cgr_commit(c)!=CGR_OK)goto fail;
    return 1;
fail:(void)cgr_abort(c);return 0;
}
static double a_loss(const cgr_cell *c,const double *x,const double *y){
    double pred[CGR_SUPPORT*CGR_OUTPUTS];if(cgr_query(c,CGR_SLOW,x,CGR_SUPPORT,pred)!=CGR_OK)return INFINITY;
    double e=0.;for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++){double d=pred[i]-y[i];e+=d*d;}return e/(CGR_SUPPORT*CGR_OUTPUTS);
}
static int a_same(const cgr_cell *a,const cgr_cell *b){
    cgr_info i,j;double x[CGR_PARAMS],y[CGR_PARAMS];
    if(cgr_inspect(a,&i)||cgr_inspect(b,&j)||i.revision!=j.revision||i.observation!=j.observation||i.active||j.active||i.steps||j.steps||i.proposed||j.proposed||i.observed||j.observed||i.consolidated||j.consolidated)return 0;
    for(unsigned k=0;k<3;k++)if(cgr_copy_bank(a,(cgr_bank)k,x)||cgr_copy_bank(b,(cgr_bank)k,y)||memcmp(x,y,sizeof x))return 0;
    return 1;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r3_parent_selftest(void){
    if(pc_r2_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};
    cgr_cell *plain=NULL,*guard=NULL,*reference=NULL,*benign=NULL,*benign_ref=NULL,*invalid=NULL;
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};
    CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&a.n==4);
    double initial[CGR_PARAMS]={0};for(unsigned i=0;i<4;i++)for(unsigned m=0;m<CGR_MICRO;m++){
        initial[(a.label[i]*CGR_INPUTS+1+i)*CGR_MICRO+m]=.1;
        initial[((1-a.label[i])*CGR_INPUTS+1+i)*CGR_MICRO+m]=-.1;
    }
    CHECK(cgr_create(initial,&plain)==CGR_OK&&cgr_create(initial,&guard)==CGR_OK&&cgr_create(initial,&reference)==CGR_OK&&cgr_create(initial,&benign)==CGR_OK&&cgr_create(initial,&benign_ref)==CGR_OK);
    double zero[CGR_PARAMS]={0};CHECK(cgr_create(zero,&invalid)==CGR_OK);
    double margin,start,x[CGR_SUPPORT*CGR_INPUTS],bad[CGR_SUPPORT*CGR_OUTPUTS],good[CGR_SUPPORT*CGR_OUTPUTS],anchor_pred[4*CGR_OUTPUTS];
    CHECK(a_gate(guard,CGR_SLOW,&a,&start)==PC_OK&&start>.7);CHECK(cgr_predict(initial,a.x,a.n,anchor_pred)==CGR_OK);
    for(unsigned i=0;i<CGR_SUPPORT;i++){
        unsigned j=i%4;memcpy(x+i*CGR_INPUTS,a.x+j*CGR_INPUTS,CGR_INPUTS*sizeof(double));
        for(unsigned k=0;k<CGR_OUTPUTS;k++){good[i*CGR_OUTPUTS+k]=k==2?.4:anchor_pred[j*CGR_OUTPUTS+k];bad[i*CGR_OUTPUTS+k]=k==2?0.:k==a.label[j]?-1.:1.;}
    }
    double loss_before=a_loss(benign,x,good);a_report rep={0};
    CHECK(a_episode(guard,&c,g,&r,ai,bi,w,1,x,bad,&rep)==A_DENIED&&rep.stage==3&&rep.accepted_steps>0&&rep.accepted_steps<CGR_STEPS);
    unsigned rejected_after=rep.accepted_steps;CHECK(a_same(guard,reference));
    CHECK(a_plain(plain,1,x,bad));CHECK(a_gate(plain,CGR_SLOW,&a,&margin)==A_DENIED);double bad_margin=margin;
    CHECK(a_episode(benign,&c,g,&r,ai,bi,w,2,x,good,&rep)==PC_OK&&rep.stage==6&&rep.accepted_steps==CGR_STEPS);
    CHECK(a_plain(benign_ref,2,x,good)&&a_same(benign,benign_ref));
    double loss_after=a_loss(benign,x,good);CHECK(loss_after<loss_before);CHECK(a_gate(benign,CGR_SLOW,&a,&margin)==PC_OK);double good_margin=margin;
    CHECK(a_episode(invalid,&c,g,&r,ai,bi,w,3,x,good,&rep)==A_DENIED&&rep.stage==1);cgr_info info;CHECK(cgr_inspect(invalid,&info)==CGR_OK&&!info.active&&!info.revision);
    CHECK(a_episode(guard,&c,g,&r,bi,ai,w,3,x,good,&rep)==PC_INVALID&&a_same(guard,reference));
    c.witness[w].provenance[0]^=1;CHECK(a_episode(guard,&c,g,&r,ai,bi,w,3,x,good,&rep)==P_LINEAGE&&a_same(guard,reference));c.witness[w].provenance[0]^=1;
    r.placements[ai].vertex[0]=4;CHECK(a_episode(guard,&c,g,&r,ai,bi,w,3,x,good,&rep)==R_GEOMETRY&&a_same(guard,reference));r.placements[ai].vertex[0]=0;
    double save=x[0];x[0]=0;CHECK(a_episode(guard,&c,g,&r,ai,bi,w,3,x,good,&rep)==A_BAD&&a_same(guard,reference));x[0]=save;
    save=good[0];good[0]=NAN;CHECK(a_episode(guard,&c,g,&r,ai,bi,w,3,x,good,&rep)==A_BAD&&a_same(guard,reference));good[0]=save;
    CHECK(cgr_begin(guard)==CGR_OK);CHECK(a_episode(guard,&c,g,&r,ai,bi,w,3,x,good,&rep)==A_BAD);CHECK(cgr_inspect(guard,&info)==CGR_OK&&info.active);CHECK(cgr_abort(guard)==CGR_OK&&a_same(guard,reference));
    /* A rejected cell remains available for a compatible episode. */
    CHECK(a_episode(guard,&c,g,&r,ai,bi,w,2,x,good,&rep)==PC_OK&&a_same(guard,benign_ref));
    printf("PC_R3_SELFTEST=PASS CHECKS=%u CELL_BYTES=%zu ANCHOR_BYTES=%zu\n",checks,cgr_payload_bytes(),sizeof a);
    printf("CONFLICT_BASELINE_MARGIN=%.9g GUARDED_REJECT_AFTER_STEPS=%u INITIAL_MARGIN=%.9g BENIGN_MARGIN=%.9g\n",bad_margin,rejected_after,start,good_margin);
    printf("BENIGN_MSE_BEFORE=%.9g BENIGN_MSE_AFTER=%.9g\n",loss_before,loss_after);
    puts("ROLLBACK=PASS BENIGN_NATIVE_PARITY=PASS RECOVERY=PASS WITNESS_BINDING=PASS AUTHORITY=NONE DOMAIN=FINITE_ANCHORS_ONLY");result=0;
done:
    cgr_destroy(plain);cgr_destroy(guard);cgr_destroy(reference);cgr_destroy(benign);cgr_destroy(benign_ref);cgr_destroy(invalid);gd_destroy(g);return result;
}
