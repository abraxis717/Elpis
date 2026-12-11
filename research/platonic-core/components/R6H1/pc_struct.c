/* Private owning bridge over exact R4C1 implementation. No raw owner exported to Rust. */
/* R0's historical main is macro-renamed but otherwise externally linked.
 * Give that test-only definition internal linkage in this owning TU. */
static int pc_r0_parent_selftest(void);
#include "pc_r4c1_owner_include.c"
#undef CHECK
#include "pc_struct.h"
_Static_assert(sizeof(o_owner)==PC_STRUCT_BYTES,"residency mismatch");
int pc_struct_new(const gd_index *g,void **out){o_owner *o=NULL;if(!out)return PC_INVALID;int rc=o_create(g,&o);if(!rc)*out=o;return rc;}
void pc_struct_free(void *o){o_destroy(o);}
int pc_struct_live(const void *v){const o_owner *o=v;return o&&o->live;}
int pc_struct_busy(const void *v){const o_owner *o=v;return o&&o->turn!=0;}
int pc_struct_rotate(void *v,const uint8_t scope[32]){
    o_owner *o=v;if(!o)return PC_INVALID;
    p_core c={0};r_registry p={0};uint8_t prov[32]={3};uint32_t edge,w,a,b;
    p_policy policy={7,4};m_arrow f={.src=0,.dst=1,.map={0,1,0,1}};
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N];
    if(add_object(&c.space.objects,1,cyclic(4))!=PC_OK||add_object(&c.space.objects,2,cyclic(2))!=PC_OK||
       m_admit(&c.space,&f,prov,&edge)!=PC_OK||p_direct(&c,edge,policy,&w)!=PC_OK||
       !r_codes(o->geometry,av,4,ac)||!r_codes(o->geometry,bv,2,bc)||
       r_admit(&c,o->geometry,&p,0,ac,&a)!=PC_OK||r_admit(&c,o->geometry,&p,1,bc,&b)!=PC_OK)return PC_INVALID;
    return o_replace(o,&c,&p,policy,scope);
}
int pc_struct_retire(void *v){return o_retire(v);}
int pc_struct_start(void *v,const uint64_t b[4]){if(!b)return PC_INVALID;o_budget budget;memcpy(budget.v,b,sizeof budget.v);uint64_t token;return o_begin(v,&budget,&token);}
int pc_struct_stop(void *v){o_owner *o=v;return o_end(o,o?o->turn:0);}
int pc_struct_dispatch(void *v,const uint8_t *q,size_t n,uint8_t out[200]){
    o_owner *o=v;o_reply r;int rc=o_call(o,o?o->turn:0,q,n,out?&r:NULL);if(rc)return rc;
    memcpy(out,r.frame,S_RES);o_le64(out+S_RES,r.ticket);return PC_OK;
}
int pc_struct_usage(const void *v,uint64_t out[4]){const o_owner *o=v;if(!o||!out||!o->turn)return O_STATE;memcpy(out,o->used.v,sizeof o->used.v);return PC_OK;}
int pc_struct_peek(const void *v,uint32_t slot,uint8_t out[104]){if(!out)return PC_INVALID;o_entry e;int rc=o_peek(v,slot,&e);if(rc)return rc;uint8_t b[104]={0};o_le64(b,e.ticket);b[8]=e.state;memcpy(b+16,e.request,S_REQ);memcpy(b+72,e.digest,32);memcpy(out,b,sizeof b);return PC_OK;}
int pc_struct_decide(void *v,uint64_t t,const uint8_t d[32],uint32_t decision){return o_review(v,t,d,decision);}
int pc_struct_reap(void *v,uint64_t t,const uint8_t d[32]){return o_reap(v,t,d);}

/* Current owner epoch scope already constructed by the qualified R4C1 path. */
int pc_struct_scope(const void *v,uint8_t out[32]){
    const o_owner *o=v;if(!o||!o->live||!out)return PC_INVALID;
    memcpy(out,o->view.forms.scope,32);return PC_OK;
}
