/* SPDX-License-Identifier: Apache-2.0 */
/* DEV only: contextual policy, bounded replayable witness DAG. */
#include "pc_r1_test_include.c"
#undef CHECK

enum { P_CAP=128, P_DENIED=7, P_LINEAGE=8, P_DIRECT=1, P_COMPOSED=2 };
typedef struct { uint8_t laws, flags; } p_policy;
typedef struct { m_arrow arrow; uint32_t first,second; uint8_t provenance[32]; p_policy policy; uint8_t kind; } p_witness;
typedef struct { m_space space; p_witness witness[P_CAP]; uint32_t count; } p_core;
static int p_same(p_policy a,p_policy b){return a.laws==b.laws&&a.flags==b.flags;}
static int p_check(const b_registry *r,const m_arrow *a,p_policy p){
    if(p.laws&~PC_LAWS || p.flags&~(M_INJECTIVE|M_SURJECTIVE|M_UNITAL))return PC_INVALID;
    uint8_t flags;int rc=m_verify(r,a,&flags);if(rc)return rc;
    /* Both endpoints must actually satisfy the selected laws. Declarations never authorize. */
    if((flags&p.flags)!=p.flags || (laws(&r->interp[a->src].value)&p.laws)!=p.laws || (laws(&r->interp[a->dst].value)&p.laws)!=p.laws)return P_DENIED;
    return PC_OK;
}
/* Replay the entire prefix (bounded, topological, no recursion). This is local
 * consistency, not cryptographic authentication or proof of historical origin. */
static int p_replay(const p_core *c,uint32_t n){
    if(!c||c->count>P_CAP||n>c->count||c->space.count>M_CAP)return PC_INVALID;
    for(uint32_t i=0;i<n;i++){
        const p_witness *w=&c->witness[i];
        if(p_check(&c->space.objects,&w->arrow,w->policy)!=PC_OK)return P_LINEAGE;
        if(w->kind==P_DIRECT){
            if(w->first>=c->space.count||w->second!=UINT32_MAX)return P_LINEAGE;
            const m_record *e=&c->space.edges[w->first];
            if(!m_equal(&e->arrow,&w->arrow)||!nonzero(e->provenance,32)||memcmp(e->provenance,w->provenance,32))return P_LINEAGE;
        }else if(w->kind==P_COMPOSED){
            if(w->first>=i||w->second>=i||nonzero(w->provenance,32))return P_LINEAGE;
            const p_witness *f=&c->witness[w->first],*g=&c->witness[w->second];m_arrow a;
            if(!p_same(f->policy,w->policy)||!p_same(g->policy,w->policy)||m_compose(&c->space.objects,&f->arrow,&g->arrow,&a)||!m_equal(&a,&w->arrow))return P_LINEAGE;
        }else return P_LINEAGE;
    }return PC_OK;
}
/* Each successful append records a distinct event, even if the arrow repeats.
 * No automatic closure, no production authority, no external mutable outputs. */
static int p_direct(p_core *c,uint32_t edge,p_policy p,uint32_t *id){
    if(!c||!id||c->count>P_CAP||c->space.count>M_CAP)return PC_INVALID;
    if(edge>=c->space.count)return PC_MISSING;
    int rc=p_replay(c,c->count);if(rc)return rc;
    const m_record *e=&c->space.edges[edge];if(!nonzero(e->provenance,32))return PC_INVALID;
    rc=p_check(&c->space.objects,&e->arrow,p);if(rc)return rc;
    if(c->count==P_CAP)return PC_LIMIT;
    p_witness w={.arrow=e->arrow,.first=edge,.second=UINT32_MAX,.policy=p,.kind=P_DIRECT};memcpy(w.provenance,e->provenance,32);
    c->witness[c->count]=w;*id=c->count++;return PC_OK;
}
static int p_compose(p_core *c,uint32_t first,uint32_t second,p_policy p,uint32_t *id){
    if(!c||!id||c->count>P_CAP)return PC_INVALID;
    if(first>=c->count||second>=c->count)return PC_MISSING;
    int rc=p_replay(c,c->count);if(rc)return rc;
    const p_witness *f=&c->witness[first],*g=&c->witness[second];
    if(!p_same(f->policy,p)||!p_same(g->policy,p))return P_DENIED;
    p_witness w={.first=first,.second=second,.policy=p,.kind=P_COMPOSED};
    rc=m_compose(&c->space.objects,&f->arrow,&g->arrow,&w.arrow);if(rc)return rc;
    rc=p_check(&c->space.objects,&w.arrow,p);if(rc)return rc;
    if(c->count==P_CAP)return PC_LIMIT;
    c->witness[c->count]=w;*id=c->count++;return PC_OK;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}checks++;}while(0)
static unsigned bitop(unsigned t,unsigned a,unsigned b){return (t>>(2*a+b))&1u;}
static int bitunit(unsigned t){for(unsigned u=0;u<2;u++)if(bitop(t,u,0)==0&&bitop(t,0,u)==0&&bitop(t,u,1)==1&&bitop(t,1,u)==1)return (int)u;return -1;}
static unsigned bitlaws(unsigned t){unsigned x=PC_ASSOC|PC_COMM;for(unsigned i=0;i<8;i++){unsigned a=i>>2,b=(i>>1)&1,c=i&1;if(bitop(t,bitop(t,a,b),c)!=bitop(t,a,bitop(t,b,c)))x&=~PC_ASSOC;}if(bitop(t,0,1)!=bitop(t,1,0))x&=~PC_COMM;if(bitunit(t)>=0)x|=PC_IDENTITY;return x;}
static int pc_r1b_parent_selftest(void){
    if(pc_r1_parent_selftest())return 1;
    unsigned checks=0,accepted=0,denied=0,refuted=0; p_core c={0},before={0};
    for(unsigned a=0;a<16;a++)CHECK(add_object(&c.space.objects,a+1,binary(a))==PC_OK);
    for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned f=0;f<4;f++){
        m_arrow x=arrow(a,b,f);unsigned flags=(f==1||f==2)?M_INJECTIVE|M_SURJECTIVE:0;int u=bitunit(a),v=bitunit(b);if(u>=0&&v>=0&&((f>>u)&1u)==(unsigned)v)flags|=M_UNITAL;
        for(unsigned l=0;l<8;l++)for(unsigned m=0;m<8;m++){
            p_policy p={(uint8_t)l,(uint8_t)m};int want=!oracle(a,b,f)?B_REFUTED:((bitlaws(a)&bitlaws(b)&l)==l&&(flags&m)==m)?PC_OK:P_DENIED;
            CHECK(p_check(&c.space.objects,&x,p)==want);if(want==PC_OK)accepted++;else if(want==P_DENIED)denied++;else refuted++;
        }
    }
    CHECK(add_object(&c.space.objects,17,cyclic(4))==PC_OK&&add_object(&c.space.objects,18,cyclic(2))==PC_OK);
    m_arrow q={.src=16,.dst=17,.map={0,1,0,1}},j={.src=17,.dst=16,.map={0,2}},identity;
    uint8_t prov[32]={3};uint32_t qe,je,ie,id=99,qw,jw,iw,cw,dw;
    CHECK(m_identity(&c.space.objects,17,&identity)==PC_OK);
    CHECK(m_admit(&c.space,&q,prov,&qe)==PC_OK&&m_admit(&c.space,&j,prov,&je)==PC_OK&&m_admit(&c.space,&identity,prov,&ie)==PC_OK);
    p_policy weak={PC_LAWS,M_UNITAL},strict={PC_LAWS,M_UNITAL|M_INJECTIVE|M_SURJECTIVE};
    before=c;CHECK(p_direct(&c,qe,strict,&id)==P_DENIED&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_direct(&c,qe,(p_policy){8,0},&id)==PC_INVALID&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_direct(&c,qe,weak,&qw)==PC_OK&&p_direct(&c,je,weak,&jw)==PC_OK&&p_direct(&c,ie,strict,&iw)==PC_OK);
    /* Composed witnesses retain both parent references. */
    CHECK(p_compose(&c,qw,jw,weak,&cw)==PC_OK&&p_compose(&c,cw,qw,weak,&dw)==PC_OK&&p_replay(&c,c.count)==PC_OK);
    before=c;id=99;CHECK(p_compose(&c,qw,iw,strict,&id)==P_DENIED&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_compose(&c,qw,qw,weak,&id)==PC_INVALID&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_compose(&c,99,qw,weak,&id)==PC_MISSING&&id==99&&!memcmp(&c,&before,sizeof c));
    /* left-zero magmas: inclusion into 3 elements and retraction, composite identity. */
    b_input left3={.n=3,.table={0,0,0,1,1,1,2,2,2},.provenance={1}};
    CHECK(add_object(&c.space.objects,19,left3)==PC_OK);m_arrow embed={.src=12,.dst=18,.map={0,1}},retract={.src=18,.dst=12,.map={0,1,0}},composite;
    /* bit table 12 = left projection. */
    uint32_t ee,re,ew,rw; p_policy open={PC_ASSOC,0},bij={PC_ASSOC,M_INJECTIVE|M_SURJECTIVE};
    CHECK(m_admit(&c.space,&embed,prov,&ee)==PC_OK&&m_admit(&c.space,&retract,prov,&re)==PC_OK);
    CHECK(m_compose(&c.space.objects,&embed,&retract,&composite)==PC_OK&&p_check(&c.space.objects,&composite,bij)==PC_OK);
    CHECK(p_direct(&c,ee,open,&ew)==PC_OK&&p_direct(&c,re,open,&rw)==PC_OK);before=c;
    CHECK(p_compose(&c,ew,rw,bij,&id)==P_DENIED&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_compose(&c,ew,rw,open,&id)==PC_OK&&p_replay(&c,c.count)==PC_OK);
    /* Corruption probes: forward reference, wrong policy, leaf provenance, map. */
    before=c;c.witness[cw].first=cw;CHECK(p_replay(&c,c.count)==P_LINEAGE);c=before;
    c.witness[cw].policy.flags=0;CHECK(p_replay(&c,c.count)==P_LINEAGE);c=before;
    c.space.edges[qe].provenance[0]^=1;CHECK(p_replay(&c,c.count)==P_LINEAGE);c=before;
    c.witness[cw].arrow.map[0]=1;CHECK(p_replay(&c,c.count)==P_LINEAGE);c=before;
    c.witness[qw].provenance[0]^=1;id=99;CHECK(p_direct(&c,ie,strict,&id)==P_LINEAGE&&id==99);c=before;
    while(c.count<P_CAP)CHECK(p_direct(&c,ie,strict,&id)==PC_OK);
    before=c;id=99;CHECK(p_direct(&c,ie,strict,&id)==PC_LIMIT&&id==99&&!memcmp(&c,&before,sizeof c));
    CHECK(p_compose(&c,iw,iw,strict,&id)==PC_LIMIT&&id==99&&!memcmp(&c,&before,sizeof c));CHECK(p_replay(&c,c.count)==PC_OK);
    printf("PC_R1B_SELFTEST=PASS CHECKS=%u CORE_BYTES=%zu WITNESS_CAP=%u\n",checks,sizeof c,P_CAP);
    printf("POLICY_CASES=%u ACCEPTED=%u POLICY_DENIED=%u MATHEMATICALLY_REFUTED=%u\n",accepted+denied+refuted,accepted,denied,refuted);
    puts("LINEAGE=BOUNDED_PREFIX_REPLAY POLICY=EVERY_STEP_SAME_EXPLICIT_POLICY FINAL_ONLY_BYPASS=REJECTED AUTHORITY=NONE PROVENANCE=SYNTHETIC_UNAUTHENTICATED");return 0;
}
