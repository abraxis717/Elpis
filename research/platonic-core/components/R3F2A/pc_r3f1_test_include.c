/* SPDX-License-Identifier: Apache-2.0 */
/* DEV: pool controller using opaque pool handles. No native coordinator,
 * no evidence authority, no production ABI or persistence. */
#include "pc_r3f0_test_include.c"
#undef CHECK
#include "pc_pool_dev.h"
enum { F1_BIND=80, F1_DIGEST=81 };
static int f1_gate(const cgp_pool *p,const cgp_handle *h,cgr_bank bank,const a_anchor *a,double *margin){
    double w[CGR_PARAMS];if(cgp_copy_bank(p,h,bank,w)!=CGR_OK)return A_NATIVE;
    if(!b_eval(w,a,margin)||*margin<B_MARGIN)return A_DENIED;
    return PC_OK;
}
static int f1_replace(cgp_pool *p,const cgp_handle *h,uint64_t revision,uint64_t obs,unsigned step,
 const double *raw,const double *replacement,const a_anchor *a,const double *x,const double *y){
    double w[CGR_PARAMS],m;
    if(cgp_copy_bank(p,h,CGR_STAGED_FAST,w)!=CGR_OK)return A_NATIVE;
    if(!b_eval(replacement,a,&m)||m<B_MARGIN)return A_DENIED;
    double before=b_loss(w,x,y),after=b_loss(replacement,x,y);
    if(!isfinite(before)||!isfinite(after)||!(after<before-B_EPS))return A_DENIED;
    return pc_pool_replace_pending(p,h,revision,obs,step,raw,replacement)==CGR_OK?PC_OK:A_NATIVE;
}
/* The source carrier must contain the selected native target vertex. This is
 * merely a synthetic placement contract, not authority to learn at that vertex. */
static int f1_binding(const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,
 uint32_t code,const cgp_handle *h,a_anchor *a){
    int rc=f_derive(c,g,r,src,dst,witness,a);if(rc)return rc;
    uint32_t v;if(!h||gd_resolve_code(g,code,&v)!=GD_OK||v!=h->key)return F1_BIND;
    for(unsigned i=0;i<r->placements[src].interpretation.n;i++)if(r->placements[src].vertex[i]==v)return PC_OK;
    return F1_BIND;
}
#include "pc_pool_episode.inc"
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int f1_image_same(const cgp_pool *p,const unsigned char *snap,unsigned char *tmp,size_t n){return pc_pool_test_image(p,tmp,n)==CGR_OK&&!memcmp(snap,tmp,n);}
static int f1_banks(const cgp_pool *p,const cgp_handle *h,const cgr_cell *ref){
    double a[CGR_PARAMS],b[CGR_PARAMS];
    for(unsigned k=0;k<3;k++)if(cgp_copy_bank(p,h,(cgr_bank)k,a)!=CGR_OK||cgr_copy_bank(ref,(cgr_bank)k,b)!=CGR_OK||memcmp(a,b,sizeof a))return 0;
    return 1;
}
static int pc_r3f1_parent_selftest(void){
    if(pc_r3f0_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL;p_core c={0};r_registry r={0};cgp_pool *p=NULL,*other=NULL;cgr_cell *ref=NULL;
    unsigned char *snap=NULL,*tmp=NULL;size_t n=0;
    CHECK(gd_create(&g)==GD_OK);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],ai,bi,e,w;
    CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&r_admit(&c,g,&r,1,bc,&bi)==PC_OK);
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};CHECK(m_admit(&c.space,&q,prov,&e)==PC_OK&&p_direct(&c,e,(p_policy){PC_LAWS,M_UNITAL},&w)==PC_OK);
    a_anchor a,b;CHECK(a_derive(&c,g,&r,ai,bi,w,&a)==PC_OK&&f_derive(&c,g,&r,ai,bi,w,&b)==PC_OK);
    b_banks initial;b_init(&initial,&a);double start[CGR_PARAMS],x[CGR_SUPPORT*CGR_INPUTS],nx[CGR_SUPPORT*CGR_INPUTS],y[CGR_SUPPORT*CGR_OUTPUTS],raw[CGR_PARAMS],bad[CGR_PARAMS];f_weights(initial.slow,start);
    uint8_t digest[32],wrong[32];cgp_handle h,neighbor,foreign,stale;cgp_stats ps;
    CHECK(cgp_create(2,&p)==CGR_OK&&cgp_create(1,&other)==CGR_OK);
    CHECK(cgp_acquire(p,av[0],start,&h)==CGR_OK&&cgp_acquire(p,bv[0],start,&neighbor)==CGR_OK&&cgp_acquire(other,av[0],start,&foreign)==CGR_OK);
    CHECK(cgp_stats_read(p,&ps)==CGR_OK&&ps.resident==2);n=ps.payload_bytes;snap=malloc(n);tmp=malloc(n);CHECK(snap&&tmp);
    CHECK(c_data(&initial,&a,2,1,0,x,y));f_rows(x,nx,CGR_SUPPORT);CHECK(ct_support_digest(nx,y,digest)==0);memcpy(wrong,digest,32);wrong[0]^=1;
    e_report rep,rs;memset(&rep,0xa5,sizeof rep);memcpy(&rs,&rep,sizeof rs);CHECK(pc_pool_test_image(p,snap,n)==CGR_OK);
#define REFUSE(H,CODE,REV,OBS,DIG,FAULT,RC) CHECK(f1_episode(p,(H),&c,g,&r,ai,bi,w,(CODE),(REV),(OBS),nx,y,(DIG),(FAULT),&rep)==(RC)&&f1_image_same(p,snap,tmp,n)&&!memcmp(&rep,&rs,sizeof rep))
    REFUSE(&foreign,ac[0],0,1,digest,0,A_BAD);
    REFUSE(&h,ac[1],0,1,digest,0,F1_BIND);
    REFUSE(&neighbor,bc[0],0,1,digest,0,F1_BIND);
    REFUSE(&h,ac[0],1,1,digest,0,E_STALE);
    REFUSE(&h,ac[0],0,1,wrong,0,F1_DIGEST);
    for(unsigned f=1;f<=11;f++){REFUSE(&h,ac[0],0,1,digest,f,E_FAULT);}
    c.witness[w].provenance[0]^=1;REFUSE(&h,ac[0],0,1,digest,0,P_LINEAGE);c.witness[w].provenance[0]^=1;
    r.placements[ai].vertex[0]=4;REFUSE(&h,ac[0],0,1,digest,0,R_GEOMETRY);r.placements[ai].vertex[0]=0;
    CHECK(cgp_begin(p,&h)==CGR_OK&&cgp_observe(p,&h,1,nx,y)==CGR_OK&&cgp_propose_update(p,&h)==CGR_OK&&cgp_copy_bank(p,&h,CGR_PROPOSAL,raw)==CGR_OK);
    CHECK(pc_pool_test_image(p,snap,n)==CGR_OK);REFUSE(&h,ac[0],0,1,digest,0,A_BAD);
    memcpy(bad,raw,sizeof bad);bad[0]+=1.;
    CHECK(pc_pool_replace_pending(p,&h,0,1,0,bad,raw)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    CHECK(pc_pool_replace_pending(p,&h,1,1,0,raw,raw)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    CHECK(pc_pool_replace_pending(p,&h,0,2,0,raw,raw)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    CHECK(pc_pool_replace_pending(p,&h,0,1,1,raw,raw)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    bad[0]=NAN;CHECK(pc_pool_replace_pending(p,&h,0,1,0,raw,bad)==CGR_NONFINITE&&f1_image_same(p,snap,tmp,n));
    CHECK(pc_pool_replace_pending(p,&foreign,0,1,0,raw,raw)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    CHECK(cgp_release(p,&h)==CGR_STATE&&cgp_reset(p)==CGR_STATE&&f1_image_same(p,snap,tmp,n));
    CHECK(cgp_abort(p,&h)==CGR_OK);stale=h;CHECK(cgp_release(p,&h)==CGR_OK&&cgp_acquire(p,av[0],start,&h)==CGR_OK&&h.generation!=stale.generation);
    CHECK(pc_pool_test_image(p,snap,n)==CGR_OK);REFUSE(&stale,ac[0],0,1,digest,0,A_BAD);
    stale=h;CHECK(cgp_reset(p)==CGR_OK&&cgp_acquire(p,av[0],start,&h)==CGR_OK&&cgp_acquire(p,bv[0],start,&neighbor)==CGR_OK&&h.epoch!=stale.epoch);
    CHECK(pc_pool_test_image(p,snap,n)==CGR_OK);REFUSE(&stale,ac[0],0,1,digest,0,A_BAD);
    stale=h;stale.slot=UINT32_MAX;REFUSE(&stale,ac[0],0,1,digest,0,A_BAD);
    stale=h;stale.key^=1;REFUSE(&stale,ac[0],0,1,digest,0,A_BAD);
    CHECK(cgp_query(p,&h,CGR_SLOW,nx,CGR_SUPPORT,y)==CGR_OK&&ct_support_digest(nx,y,digest)==0);
    REFUSE(&h,ac[0],0,1,digest,0,A_DENIED);
    for(unsigned regime=0;regime<4;regime++){
        CHECK(cgp_reset(p)==CGR_OK&&cgp_acquire(p,av[0],start,&h)==CGR_OK&&cgp_acquire(p,bv[0],start,&neighbor)==CGR_OK&&cgr_create(start,&ref)==CGR_OK);
        unsigned full=0,projected=0,fallback=0;double margin=INFINITY;
        for(unsigned ep=1;ep<=C_EPISODES;ep++){
            CHECK(c_data(&initial,&a,regime,ep,0,x,y));f_rows(x,nx,CGR_SUPPORT);CHECK(ct_support_digest(nx,y,digest)==0);
            e_report z;CHECK(f_episode(ref,&c,g,&r,ai,bi,w,ep-1,ep,nx,y,0,&z)==PC_OK);
            CHECK(f1_episode(p,&h,&c,g,&r,ai,bi,w,ac[0],ep-1,ep,nx,y,digest,0,&rep)==PC_OK);
            CHECK(rep.accepted==CGR_STEPS&&rep.b.full==z.b.full&&rep.b.projected==z.b.projected&&rep.b.scaled==z.b.scaled&&rep.b.trials==z.b.trials&&rep.d.jac==z.d.jac&&rep.d.endpoint==z.d.endpoint&&rep.d.fallback==z.d.fallback);
            CHECK(f1_banks(p,&h,ref));cgr_info info;CHECK(cgp_inspect(p,&h,&info)==CGR_OK&&info.revision==ep&&info.observation==ep&&!info.active&&!info.steps&&!info.proposed&&!info.consolidated&&!info.observed);
            CHECK(f1_gate(p,&h,CGR_SLOW,&b,&margin)==PC_OK&&f1_gate(p,&h,CGR_FAST,&b,&margin)==PC_OK);
            CHECK(cgp_inspect(p,&neighbor,&info)==CGR_OK&&info.revision==0&&!info.active&&!info.observation);
            CHECK(cgp_copy_bank(p,&neighbor,CGR_SLOW,raw)==CGR_OK&&!memcmp(raw,start,sizeof raw)&&cgp_copy_bank(p,&neighbor,CGR_FAST,raw)==CGR_OK&&!memcmp(raw,start,sizeof raw));
            full+=rep.b.full;projected+=rep.b.projected;fallback+=rep.d.fallback;
            if(ep==64){CHECK(pc_pool_test_image(p,snap,n)==CGR_OK);memcpy(&rs,&rep,sizeof rs);REFUSE(&h,ac[0],ep,ep,digest,0,E_STALE);
                CHECK(c_data(&initial,&a,regime,ep+1,0,x,y));f_rows(x,nx,CGR_SUPPORT);CHECK(ct_support_digest(nx,y,digest)==0);REFUSE(&h,ac[0],ep,ep+1,digest,11,E_FAULT);}
        }
        CHECK(c_data(&initial,&a,regime,0,1,x,y));f_rows(x,nx,CGR_SUPPORT);CHECK(cgp_copy_bank(p,&h,CGR_SLOW,raw)==CGR_OK);double loss=b_loss(raw,nx,y);CHECK(isfinite(loss)&&loss==a_loss(ref,nx,y));
        printf("F1_BENCH REGIME=%u EPISODES=%u FULL=%u PROJECTED=%u FALLBACK=%u HELD_MSE=%.9g MARGIN=%.9g BANK_PARITY=BYTE_EXACT NEIGHBOR=UNCHANGED\n",regime,C_EPISODES,full,projected,fallback,loss,margin);cgr_destroy(ref);ref=NULL;
    }
    printf("PC_R3F1_SELFTEST=PASS CHECKS=%u POOL_EPISODES=512 ROLLBACK_POINTS=11 POOL_BYTES=%zu\n",checks,n);
    puts("AUTHORITY=NONE SCOPE=PRIVATE_NATIVE_POOL OPAQUE_HANDLES=PASS RUNTIMECORE=NOT_TESTED ECS_C=NOT_TESTED");result=0;
done:free(snap);free(tmp);cgr_destroy(ref);cgp_destroy(p);cgp_destroy(other);gd_destroy(g);return result;
}
