/* DEV fixed structural fixture; no independent session or transaction owner. */
#define CT_INVALID PC_PARENT_CT_INVALID
#define ct_support_digest pc_parent_support_digest
#include "pc_r3f1_test_include.c"
#undef ct_support_digest
#undef CT_INVALID
#undef CHECK
#include "pc_ct_dev.h"
#include "pc_owner.h"
#include "pc_binding_digest.inc"
typedef struct {const p_core *core;const r_registry *registry;uint32_t src,dst,witness;unsigned fault;unsigned *calls;} f2b_context;
typedef struct {f2b_context base;uint8_t origin[32];} b4_context;
typedef struct {p_core c;r_registry r;uint32_t ai,bi,w;unsigned calls;} owner_fixture;
static int init_fixture(owner_fixture *f,const gd_index *g,b4_context *cfg){
    memset(f,0,sizeof *f);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N],e;
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}};uint8_t prov[32]={1};
    if(add_object(&f->c.space.objects,1,cyclic(4))!=PC_OK||add_object(&f->c.space.objects,2,cyclic(2))!=PC_OK||
       !r_codes(g,av,4,ac)||!r_codes(g,bv,2,bc)||r_admit(&f->c,g,&f->r,0,ac,&f->ai)!=PC_OK||
       r_admit(&f->c,g,&f->r,1,bc,&f->bi)!=PC_OK||m_admit(&f->c.space,&q,prov,&e)!=PC_OK||
       p_direct(&f->c,e,(p_policy){PC_LAWS,M_UNITAL},&f->w)!=PC_OK)return CT_INVARIANT;
    *cfg=(b4_context){{&f->c,&f->r,f->ai,f->bi,f->w,0,&f->calls},{9}};return 0;
}
int pc_f2b_episode(cgp_pool *pool,const cgp_handle *h,const gd_index *g,uint32_t code,uint64_t rev,uint64_t token,const double *x,const double *y,const uint8_t digest[32],const void *opaque){
    const f2b_context *cfg=opaque;e_report rep;
    if(!cfg||!cfg->calls)return CT_INVALID;
    ++*cfg->calls;
    return f1_episode(pool,h,cfg->core,g,cfg->registry,cfg->src,cfg->dst,cfg->witness,code,rev,token,x,y,digest,cfg->fault,&rep);
}
int pc_bound_authorize(const gd_index *g,uint32_t code,const void *opaque,const uint8_t committed[32]){
    const b4_context *cfg=opaque;uint8_t digest[32];
    return cfg&&committed&&!b4_digest(cfg->base.core,g,cfg->base.registry,cfg->base.src,cfg->base.dst,cfg->base.witness,code,cfg->origin,digest)&&!memcmp(digest,committed,32);
}
const void *pc_bound_base(const void *opaque){const b4_context *cfg=opaque;return cfg?&cfg->base:NULL;}
int pc_owner_invoke(ct_runtime *rt,const gd_index *g,uint64_t token,uint32_t code,const eve_key *key,const uint8_t id[32],const double *x,const double *y){
    owner_fixture f;b4_context cfg;int rc=init_fixture(&f,g,&cfg);if(rc)return rc;
    return pc_owner_adapt_bound(rt,token,code,key,id,x,y,&cfg);
}
/* Assay-only preparation, before a turn: independent direct-pool reference.
 * No session, authority, resident state or transaction is accessed here. */
int pc_owner_data(const gd_index *g,uint32_t code,uint32_t regime,uint32_t ep,pc_owner_sample *out){
    if(!out||regime>=4||!ep||ep>9)return CT_INVALID;
    owner_fixture f;b4_context cfg;int rc=init_fixture(&f,g,&cfg);if(rc)return rc;
    a_anchor a; if(a_derive(&f.c,g,&f.r,f.ai,f.bi,f.w,&a)!=PC_OK)return CT_INVARIANT;
    b_banks initial;b_init(&initial,&a);pc_owner_sample s={0};f_weights(initial.slow,s.initial);
    if(b4_digest(&f.c,g,&f.r,f.ai,f.bi,f.w,code,cfg.origin,s.provenance)!=PC_OK)return CT_INVALID;
    uint32_t vertex;if(gd_resolve_code(g,code,&vertex)!=GD_OK)return CT_INVALID;
    cgp_pool *pool=NULL;cgp_handle h;rc=cgp_create(1,&pool);if(rc)return rc;
    rc=cgp_acquire(pool,vertex,s.initial,&h);if(rc)goto done;
    for(unsigned i=1;i<=ep;i++){
        double x[160];uint8_t digest[32];e_report rep;
        if(!c_data(&initial,&a,regime,i,0,x,s.y)){rc=CT_INVARIANT;goto done;}
        f_rows(x,s.x,CGR_SUPPORT);rc=pc_parent_support_digest(s.x,s.y,digest);if(rc)goto done;
        rc=f1_episode(pool,&h,&f.c,g,&f.r,f.ai,f.bi,f.w,code,i-1,i,s.x,s.y,digest,0,&rep);if(rc)goto done;
    }
    rc=cgp_copy_bank(pool,&h,CGR_SLOW,s.slow);if(rc)goto done;
    rc=cgp_copy_bank(pool,&h,CGR_FAST,s.fast);if(rc)goto done;
    *out=s;
done:cgp_destroy(pool);return rc;
}
