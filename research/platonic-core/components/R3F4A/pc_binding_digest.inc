/* DEV canonical content commitment. Requires the qualified R2 types/functions.
 * No raw structs, slots, padding, floating-point bytes or authority decisions. */
#include "elpis/sha256.h"
static void b4_u32(elpis_sha256_ctx *h,uint32_t v){uint8_t le[4];put32(le,v);elpis_sha256_update(h,le,sizeof le);}
static void b4_form(elpis_sha256_ctx *h,const pc_key *k,const b_input *v){
    elpis_sha256_update(h,k->bytes,PC_WIRE);
    elpis_sha256_update(h,&v->n,1);
    elpis_sha256_update(h,v->table,B_N*B_N);
    elpis_sha256_update(h,v->provenance,32);
}
static void b4_place(elpis_sha256_ctx *h,const r_placement *p){
    b4_form(h,&p->key,&p->interpretation);
    for(unsigned i=0;i<p->interpretation.n;i++){b4_u32(h,p->code[i]);b4_u32(h,p->vertex[i]);}
}
static int b4_digest(const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,uint32_t code,const uint8_t origin[32],uint8_t out[32]){
    if(!origin||!out||!nonzero(origin,32))return PC_INVALID;
    r_projection p;int rc=r_project(c,g,r,src,dst,witness,&p);if(rc)return rc;
    const p_witness *root=&c->witness[witness];
    if(!p_same(root->policy,(p_policy){PC_LAWS,M_UNITAL})||p.count>4||r->placements[dst].interpretation.n!=2)return PC_INVALID;
    unsigned found=0;for(unsigned i=0;i<p.count;i++)found+=(r->placements[src].code[i]==code);if(found!=1)return PC_INVALID;
    /* p_replay via r_project proves indices, bounded DAG, maps and policy.
     * Hash parent content rather than process-local IDs; duplicate equivalent
     * content has the same digest, but different derivation/provenance does not. */
    uint8_t nodes[P_CAP][32];const b_registry *b=&c->space.objects;
    static const char node_domain[]="elpis.platonic.witness.node.v1";
    for(uint32_t i=0;i<=witness;i++){
        const p_witness *w=&c->witness[i];elpis_sha256_ctx h;elpis_sha256_init(&h);
        elpis_sha256_update(&h,node_domain,sizeof node_domain-1);
        elpis_sha256_update(&h,&w->kind,1);elpis_sha256_update(&h,&w->policy.laws,1);elpis_sha256_update(&h,&w->policy.flags,1);
        b4_form(&h,&b->forms.keys[w->arrow.src],&b->interp[w->arrow.src].value);
        b4_form(&h,&b->forms.keys[w->arrow.dst],&b->interp[w->arrow.dst].value);
        elpis_sha256_update(&h,w->arrow.map,B_N);
        if(w->kind==P_DIRECT)elpis_sha256_update(&h,w->provenance,32);
        else{elpis_sha256_update(&h,nodes[w->first],32);elpis_sha256_update(&h,nodes[w->second],32);}
        elpis_sha256_final(&h,nodes[i]);
    }
    static const char domain[]="elpis.platonic.evidence-binding.v1";
    static const char profile[]="r97w-r3d-bias-last-margin-0.7-v1";
    elpis_sha256_ctx h;uint8_t digest[32];elpis_sha256_init(&h);
    elpis_sha256_update(&h,domain,sizeof domain-1);elpis_sha256_update(&h,profile,sizeof profile-1);
    elpis_sha256_update(&h,nodes[witness],32);b4_place(&h,&r->placements[src]);b4_place(&h,&r->placements[dst]);b4_u32(&h,code);
    elpis_sha256_update(&h,origin,32);elpis_sha256_final(&h,digest);memcpy(out,digest,32);return PC_OK;
}
