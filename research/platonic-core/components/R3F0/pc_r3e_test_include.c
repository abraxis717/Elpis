/* SPDX-License-Identifier: Apache-2.0 */
/* DEV ONLY: exclusively owned native CGC cell. No pool/RuntimeCore authority.
 * The private header is intentional: public ABI lacks corrected proposal admission.
 * Only the pending proposal array may be replaced; all lifecycle changes use CGR. */
#include "pc_r3d_test_include.c"
#undef CHECK
#include "cgc_cell_internal.h"
enum { E_STALE=70, E_FAULT=71 };
typedef struct { b_stats b; d_stats d; unsigned accepted; } e_report;

/* Reject stale raw proposals and stage mismatches without mutation.
 * Caller owns the private cell, anchors and support arrays for the full call. */
static int e_replace(cgr_cell *cell, unsigned step, const double *raw,
                     const double *replacement, const a_anchor *a) {
    double m, oldloss, newloss;
    if(!cell||!raw||!replacement||!a||!cell->active||!cell->observed||
       !cell->proposed||cell->consolidated||step>=CGR_STEPS||cell->steps!=step||
       memcmp(cell->proposal,raw,sizeof cell->proposal))return A_BAD;
    if(!b_eval(replacement,a,&m)||m<B_MARGIN)return A_DENIED;
    oldloss=b_loss(cell->sf,cell->x,cell->y);
    newloss=b_loss(replacement,cell->x,cell->y);
    if(!isfinite(oldloss)||!isfinite(newloss)||!(newloss<oldloss-B_EPS))return A_DENIED;
    memcpy(cell->proposal,replacement,sizeof cell->proposal);
    return PC_OK;
}
static int e_episode(cgr_cell *cell,const p_core *c,const gd_index *g,const r_registry *r,
                     uint32_t src,uint32_t dst,uint32_t witness,uint64_t expected,
                     uint64_t obs,const double *x,const double *y,unsigned fault,e_report *report){
    if(!cell||!x||!y||!report||!obs||fault>11||fegetround()!=FE_TONEAREST)return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_INPUTS;i++)if(!isfinite(x[i])||(i%CGR_INPUTS==0&&x[i]!=1.))return A_BAD;
    for(unsigned i=0;i<CGR_SUPPORT*CGR_OUTPUTS;i++)if(!isfinite(y[i]))return A_BAD;
    cgr_info info;
    if(cgr_inspect(cell,&info)!=CGR_OK||info.active)return A_BAD;
    if(info.revision!=expected||obs<=info.observation)return E_STALE;
    a_anchor a;int rc=a_derive(c,g,r,src,dst,witness,&a);if(rc)return rc;
    e_report z={.b={.min_margin=INFINITY}};double m,slow[CGR_PARAMS],fast[CGR_PARAMS];
    if(a_gate(cell,CGR_SLOW,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=m;if(a_gate(cell,CGR_FAST,&a,&m)!=PC_OK)return A_DENIED;
    z.b.min_margin=fmin(z.b.min_margin,m);
    if(cgr_copy_bank(cell,CGR_SLOW,slow)!=CGR_OK)return A_NATIVE;
    double start=b_loss(slow,x,y);if(!isfinite(start))return A_NATIVE;
    if(cgr_begin(cell)!=CGR_OK)return A_NATIVE;
#define E_NATIVE(expr) do{if((expr)!=CGR_OK){rc=A_NATIVE;goto abort;}}while(0)
#define E_GATE(bank) do{rc=a_gate(cell,bank,&a,&m);if(rc)goto abort;z.b.min_margin=fmin(z.b.min_margin,m);}while(0)
#define E_INJECT(n) do{if(fault==(n)){rc=E_FAULT;goto abort;}}while(0)
    E_NATIVE(cgr_observe(cell,obs,x,y));
    for(unsigned t=0;t<CGR_STEPS;t++){
        double p[CGR_PARAMS],dir[CGR_PARAMS],corrected[CGR_PARAMS];
        E_NATIVE(cgr_copy_bank(cell,CGR_STAGED_FAST,fast));
        double loss=b_loss(fast,x,y);if(!isfinite(loss)){rc=A_NATIVE;goto abort;}
        E_NATIVE(cgr_propose_update(cell));E_NATIVE(cgr_copy_bank(cell,CGR_PROPOSAL,p));
        z.b.trials++;c_trials++;
        int full=0;
        if(b_eval(p,&a,&m)&&m>=B_MARGIN){double l=b_loss(p,x,y);full=isfinite(l)&&l<loss-B_EPS;}
        if(full)z.b.full++;
        else{
            if(d_endpoint(fast,p,&a,x,y,loss,corrected,&z.b,&z.d)){z.b.projected++;z.d.endpoint++;}
            else{
                z.d.fallback++;for(unsigned i=0;i<CGR_PARAMS;i++)dir[i]=p[i]-fast[i];
                double scale[CGR_PARAMS],proj[CGR_PARAMS];
                int ok1=b_candidate(fast,dir,&a,x,y,loss,scale,&z.b),ok2=0;
                z.d.jac++;if(b_direction(fast,&a,dir))ok2=b_candidate(fast,dir,&a,x,y,loss,proj,&z.b);
                if(ok2&&(!ok1||b_loss(proj,x,y)<b_loss(scale,x,y))){memcpy(corrected,proj,sizeof corrected);z.b.projected++;}
                else if(ok1){memcpy(corrected,scale,sizeof corrected);z.b.scaled++;}
                else{z.b.stalled++;rc=A_DENIED;goto abort;}
            }
            rc=e_replace(cell,t,p,corrected,&a);if(rc)goto abort;
        }
        E_GATE(CGR_PROPOSAL);E_NATIVE(cgr_learn(cell));E_GATE(CGR_STAGED_FAST);
        z.accepted++;E_INJECT(t+1u);
    }
    E_NATIVE(cgr_consolidate(cell));E_GATE(CGR_STAGED_SLOW);E_INJECT(9);
    E_NATIVE(cgr_copy_bank(cell,CGR_STAGED_SLOW,slow));
    double end=b_loss(slow,x,y);if(!isfinite(end)||!(end<start-B_EPS)){rc=A_DENIED;goto abort;}
    E_NATIVE(cgr_reset_fast(cell));E_GATE(CGR_STAGED_FAST);E_INJECT(10);
    /* Revalidate exact witness at publication boundary. Exclusive ownership is
       required; this is not concurrency or authenticated evidence handling. */
    a_anchor again;rc=a_derive(c,g,r,src,dst,witness,&again);if(rc)goto abort;
    if(a.n!=again.n||memcmp(a.x,again.x,sizeof a.x)||memcmp(a.label,again.label,sizeof a.label)){rc=E_STALE;goto abort;}
    E_INJECT(11);
    E_NATIVE(cgr_commit(cell));*report=z;return PC_OK;
abort:
    if(cgr_abort(cell)!=CGR_OK)rc=A_NATIVE;
    return rc; /* report remains unchanged on refusal */
#undef E_NATIVE
#undef E_GATE
#undef E_INJECT
}
static int e_banks(const cgr_cell *cell,const b_banks *banks){
    double p[CGR_PARAMS];
    return cgr_copy_bank(cell,CGR_SLOW,p)==CGR_OK&&!memcmp(p,banks->slow,sizeof p)&&
           cgr_copy_bank(cell,CGR_FAST,p)==CGR_OK&&!memcmp(p,banks->fast,sizeof p);
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r3e_parent_selftest(void){
    if(pc_r3d_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};
    cgr_cell *cell=NULL,*plain=NULL;
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&a.n==4);
    b_banks initial;b_init(&initial,&a);
    double x[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS],raw[CGR_PARAMS],wrong[CGR_PARAMS],zero[CGR_PARAMS]={0};
    CHECK(c_data(&initial,&a,2,1,0,x,y));CHECK(cgr_create(initial.slow,&cell)==CGR_OK);
    unsigned char snap[sizeof(cgr_cell)];memcpy(snap,cell,sizeof snap);
    e_report er,report_before;memset(&er,0xA5,sizeof er);memcpy(&report_before,&er,sizeof er);
    /* Native cell rollback at each step, after consolidation/reset, before publication. */
    for(unsigned f=1;f<=11;f++){
        CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,f,&er)==E_FAULT);
        CHECK(!memcmp(snap,cell,sizeof snap)&&!memcmp(&er,&report_before,sizeof er));
    }
    CHECK(e_episode(cell,&c,g,&r,ai,bi,w,1,1,x,y,0,&er)==E_STALE&&!memcmp(snap,cell,sizeof snap));
    double save=y[0];y[0]=NAN;CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,0,&er)==A_BAD&&!memcmp(snap,cell,sizeof snap));y[0]=save;
    c.witness[w].provenance[0]^=1;CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,0,&er)==P_LINEAGE&&!memcmp(snap,cell,sizeof snap));c.witness[w].provenance[0]^=1;
    r.placements[ai].vertex[0]=4;CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,0,&er)==R_GEOMETRY&&!memcmp(snap,cell,sizeof snap));r.placements[ai].vertex[0]=0;
    CHECK(e_replace(cell,0,zero,zero,&a)==A_BAD&&!memcmp(snap,cell,sizeof snap));
    CHECK(cgr_begin(cell)==CGR_OK&&cgr_observe(cell,1,x,y)==CGR_OK&&cgr_propose_update(cell)==CGR_OK);
    CHECK(cgr_copy_bank(cell,CGR_PROPOSAL,raw)==CGR_OK);memcpy(wrong,raw,sizeof wrong);wrong[0]+=1.;
    unsigned char active[sizeof(cgr_cell)];memcpy(active,cell,sizeof active);
    CHECK(e_replace(cell,0,wrong,raw,&a)==A_BAD&&!memcmp(active,cell,sizeof active));
    CHECK(e_replace(cell,1,raw,raw,&a)==A_BAD&&!memcmp(active,cell,sizeof active));
    CHECK(e_replace(cell,0,raw,zero,&a)==A_DENIED&&!memcmp(active,cell,sizeof active));
    CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,0,&er)==A_BAD&&!memcmp(active,cell,sizeof active));
    CHECK(cgr_abort(cell)==CGR_OK&&!memcmp(snap,cell,sizeof snap));
    CHECK(cgr_predict(initial.slow,x,CGR_SUPPORT,y)==CGR_OK);
    CHECK(e_episode(cell,&c,g,&r,ai,bi,w,0,1,x,y,0,&er)==A_DENIED&&!memcmp(snap,cell,sizeof snap)&&!memcmp(&er,&report_before,sizeof er));
    cgr_destroy(cell);cell=NULL;
    for(unsigned regime=0;regime<4;regime++){
        b_banks banks=initial;CHECK(cgr_create(initial.slow,&cell)==CGR_OK);
        if(!regime)CHECK(cgr_create(initial.slow,&plain)==CGR_OK);
        unsigned full=0,projected=0,fallback=0;double margin=INFINITY;
        for(unsigned ep=1;ep<=C_EPISODES;ep++){
            CHECK(c_data(&initial,&a,regime,ep,0,x,y));b_stats bs={0};d_stats ds={0};
            c_trials=0;CHECK(d_bound(&banks,&c,g,&r,ai,bi,w,x,y,&bs,&ds)==PC_OK&&bs.stalled==0);
            c_trials=0;CHECK(e_episode(cell,&c,g,&r,ai,bi,w,ep-1,ep,x,y,0,&er)==PC_OK);
            CHECK(er.accepted==CGR_STEPS&&er.b.full==bs.full&&er.b.projected==bs.projected&&er.b.scaled==bs.scaled&&er.b.trials==bs.trials&&er.d.jac==ds.jac&&er.d.endpoint==ds.endpoint&&er.d.fallback==ds.fallback);
            CHECK(e_banks(cell,&banks));cgr_info info;
            CHECK(cgr_inspect(cell,&info)==CGR_OK&&info.revision==ep&&info.observation==ep&&!info.active&&!info.steps&&!info.proposed&&!info.consolidated&&!info.observed);
            CHECK(cgr_copy_bank(cell,CGR_INITIAL,raw)==CGR_OK&&!memcmp(raw,initial.slow,sizeof raw));
            CHECK(a_gate(cell,CGR_SLOW,&a,&margin)==PC_OK&&a_gate(cell,CGR_FAST,&a,&margin)==PC_OK);
            if(!regime)CHECK(a_plain(plain,ep,x,y)&&a_same(cell,plain));
            full+=er.b.full;projected+=er.b.projected;fallback+=er.d.fallback;
            if(ep==64){
                memcpy(snap,cell,sizeof snap);memcpy(&report_before,&er,sizeof er);
                CHECK(c_data(&initial,&a,regime,ep+1,0,x,y));
                CHECK(e_episode(cell,&c,g,&r,ai,bi,w,ep,ep+1,x,y,11,&er)==E_FAULT);
                CHECK(!memcmp(snap,cell,sizeof snap)&&!memcmp(&er,&report_before,sizeof er));
            }
            memcpy(snap,cell,sizeof snap);CHECK(e_episode(cell,&c,g,&r,ai,bi,w,ep,ep,x,y,0,&er)==E_STALE&&!memcmp(snap,cell,sizeof snap));
        }
        CHECK(c_data(&initial,&a,regime,0,1,x,y));
        printf("E_BENCH REGIME=%u EPISODES=%u FULL=%u PROJECTED=%u FALLBACK=%u HELD=%.9g MARGIN=%.9g PARITY=BYTE_EXACT\n",regime,C_EPISODES,full,projected,fallback,a_loss(cell,x,y),margin);
        cgr_destroy(cell);cell=NULL;cgr_destroy(plain);plain=NULL;
    }
    printf("PC_R3E_SELFTEST=PASS CHECKS=%u NATIVE_EPISODES=512 ROLLBACK_POINTS=11\n",checks);
    puts("AUTHORITY=NONE SCOPE=PRIVATE_NATIVE_CELL PROPOSAL_BRIDGE=DEV_INTERNAL_ONLY RUNTIMECORE=NOT_TESTED STALL=ABORT");
    result=0;
done:cgr_destroy(cell);cgr_destroy(plain);gd_destroy(g);return result;
}
