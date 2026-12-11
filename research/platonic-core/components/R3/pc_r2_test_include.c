/* SPDX-License-Identifier: Apache-2.0 */
/* DEV only: borrowed immutable geometry, no residency/transport authority. */
#include "pc_r1b_test_include.c"
#undef CHECK
#include "elpis/geodome.h"

enum { R_CAP=128, R_GEOMETRY=9, R_STALE=10 };
typedef struct { uint32_t slot, code[B_N], vertex[B_N]; pc_key key; b_input interpretation; } r_placement;
typedef struct { r_placement placements[R_CAP]; uint32_t count; } r_registry;
typedef struct { uint32_t from,to,arc; } r_pair;
typedef struct { uint32_t count; r_pair pairs[B_N]; } r_projection;
/* Bind to exact canonical nominal key and immutable interpretation snapshot.
 * Synthetic slot IDs remain process-local. Caller owns geometry and core lifetime. */
static int r_live(const p_core *c,const gd_index *g,const r_placement *p){
    const b_registry *b=&c->space.objects;
    if(object(b,p->slot)!=PC_OK||!identical(&p->key,&b->forms.keys[p->slot])||memcmp(&p->interpretation,&b->interp[p->slot].value,sizeof(b_input)))return R_STALE;
    for(unsigned i=0;i<B_N;i++){
        if(i>=p->interpretation.n){if(p->code[i]!=GD_NONE||p->vertex[i]!=GD_NONE)return R_STALE;continue;}
        uint32_t v=GD_NONE,code=GD_NONE;
        if(gd_resolve_code(g,p->code[i],&v)!=GD_OK||v!=p->vertex[i]||gd_vertex_code(g,v,&code)!=GD_OK||code!=p->code[i])return R_GEOMETRY;
        for(unsigned j=0;j<i;j++)if(p->vertex[j]==v)return PC_CONFLICT;
    }return PC_OK;
}
static int r_validate(const p_core *c,const gd_index *g,const r_registry *r){
    if(!c||!g||!r||r->count>R_CAP)return PC_INVALID;
    for(unsigned i=0;i<r->count;i++){
        const r_placement *p=&r->placements[i];int rc=r_live(c,g,p);if(rc)return rc;
        for(unsigned j=0;j<i;j++)for(unsigned a=0;a<p->interpretation.n;a++)for(unsigned b=0;b<r->placements[j].interpretation.n;b++)if(p->vertex[a]==r->placements[j].vertex[b])return PC_CONFLICT;
    }return PC_OK;
}
/* Multiple realizations per form; exclusive vertices within this registry only.
 * Exact repeat is idempotent. No allocation, no native state writes. */
static int r_admit(const p_core *c,const gd_index *g,r_registry *r,uint32_t slot,const uint32_t codes[B_N],uint32_t *id){
    if(!codes||!id)return PC_INVALID;
    int rc=r_validate(c,g,r);if(rc)return rc;
    const b_registry *b=&c->space.objects;rc=object(b,slot);if(rc)return rc;
    r_placement p={.slot=slot,.key=b->forms.keys[slot],.interpretation=b->interp[slot].value};
    for(unsigned i=0;i<B_N;i++){
        p.code[i]=codes[i];p.vertex[i]=GD_NONE;
        if(i<p.interpretation.n){if(gd_resolve_code(g,codes[i],&p.vertex[i])!=GD_OK)return R_GEOMETRY;}
        else if(codes[i]!=GD_NONE)return PC_INVALID;
    }
    rc=r_live(c,g,&p);if(rc)return rc;
    for(unsigned i=0;i<r->count;i++){
        const r_placement *q=&r->placements[i];
        if(q->slot==slot&&!memcmp(q->code,p.code,sizeof p.code)){*id=i;return PC_OK;}
        for(unsigned a=0;a<p.interpretation.n;a++)for(unsigned bidx=0;bidx<q->interpretation.n;bidx++)if(p.vertex[a]==q->vertex[bidx])return PC_CONFLICT;
    }
    if(r->count==R_CAP)return PC_LIMIT;
    r->placements[r->count]=p;*id=r->count++;return PC_OK;
}
/* Project only a replay-verified witness onto exact typed endpoints.
 * arc is diagnostic physical adjacency, GD_NONE for nonedges/self. No paths,
 * no scheduling, no execution, no authority. A nonedge does not refute a morphism. */
static int r_project(const p_core *c,const gd_index *g,const r_registry *r,uint32_t src,uint32_t dst,uint32_t witness,r_projection *out){
    if(!out)return PC_INVALID;
    int rc=r_validate(c,g,r);if(rc)return rc;
    if(c->count>P_CAP)return PC_INVALID;
    if(src>=r->count||dst>=r->count||witness>=c->count)return PC_MISSING;
    rc=p_replay(c,c->count);if(rc)return rc;
    const r_placement *a=&r->placements[src],*b=&r->placements[dst];const m_arrow *f=&c->witness[witness].arrow;
    if(a->slot!=f->src||b->slot!=f->dst)return PC_INVALID;
    r_projection p={.count=a->interpretation.n};
    for(unsigned i=0;i<p.count;i++){
        r_pair *q=&p.pairs[i];q->from=a->vertex[i];q->to=b->vertex[f->map[i]];q->arc=GD_NONE;
        gd_status s=gd_arc_id(g,q->from,q->to,&q->arc);
        if(s==GD_NONEDGE)q->arc=GD_NONE;else if(s!=GD_OK)return R_GEOMETRY;
        else {uint32_t u,v;if(gd_arc_endpoints(g,q->arc,&u,&v)!=GD_OK||u!=q->from||v!=q->to)return R_GEOMETRY;}
    }*out=p;return PC_OK;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int r_codes(const gd_index *g,const uint32_t *v,unsigned n,uint32_t out[B_N]){for(unsigned i=0;i<B_N;i++){out[i]=GD_NONE;if(i<n&&gd_vertex_code(g,v[i],&out[i])!=GD_OK)return 0;}return 1;}
static int pc_r2_parent_selftest(void){
    if(pc_r1b_parent_selftest())return 1;
    unsigned checks=0;int result=1;gd_index *g=NULL; p_core c={0};r_registry r={0},before={0};
    CHECK(gd_create(&g)==GD_OK&&g);size_t payload=gd_payload_bytes(g);CHECK(payload>0);
    /* Full sealed index round trips. No geometry arrays copied or serialized. */
    for(uint32_t v=0;v<GD_VERTICES;v++){uint32_t code=GD_NONE,u=GD_NONE;CHECK(gd_vertex_code(g,v,&code)==GD_OK&&gd_resolve_code(g,code,&u)==GD_OK&&u==v);}
    for(uint32_t arc=0;arc<GD_ARCS;arc++){uint32_t u,v,x=GD_NONE;CHECK(gd_arc_endpoints(g,arc,&u,&v)==GD_OK&&gd_arc_id(g,u,v,&x)==GD_OK&&x==arc);}
    uint32_t nb[6],nn=0,far=GD_NONE,unused=GD_NONE,arc=GD_NONE;
    CHECK(gd_neighbors(g,0,nb,&nn)==GD_OK&&nn>=2&&nn<=6);
    for(uint32_t i=1;i<GD_VERTICES;i++)if(gd_arc_id(g,0,i,&arc)==GD_NONEDGE){far=i;break;}
    CHECK(far!=GD_NONE);
    for(uint32_t i=0;i<GD_CAPACITY;i++){uint32_t u;if(gd_resolve_code(g,i,&u)==GD_UNOCCUPIED){unused=i;break;}}
    CHECK(unused!=GD_NONE);
    CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK&&add_object(&c.space.objects,3,cyclic(4))==PC_OK);
    uint32_t av[4]={0},bv[2]={far,nb[0]},cv[4]={nb[1]},dv[4]={0};unsigned a=1,b=1,d=0;
    for(uint32_t v=1;v<GD_VERTICES&&(a<4||b<4||d<4);v++)if(v!=far&&v!=nb[0]&&v!=nb[1]){if(a<4)av[a++]=v;else if(b<4)cv[b++]=v;else dv[d++]=v;}
    CHECK(a==4&&b==4&&d==4);
    uint32_t ac[B_N],bc[B_N],cc[B_N],dc[B_N];CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc)&&r_codes(g,cv,4,cc)&&r_codes(g,dv,4,dc));
    uint32_t ai,bi,ci,di,id=99;CHECK(r_admit(&c,g,&r,0,ac,&ai)==PC_OK&&ai==0);
    CHECK(r_admit(&c,g,&r,1,bc,&bi)==PC_OK&&bi==1);
    CHECK(r_admit(&c,g,&r,0,cc,&ci)==PC_OK&&ci==2);
    CHECK(r_admit(&c,g,&r,2,dc,&di)==PC_OK&&di==3);
    CHECK(!directly_related(&c.space.objects,0,2));
    before=r;CHECK(r_admit(&c,g,&r,0,ac,&id)==PC_OK&&id==ai&&!memcmp(&r,&before,sizeof r));id=99;
    CHECK(r_admit(&c,g,&r,2,ac,&id)==PC_CONFLICT&&id==99&&!memcmp(&r,&before,sizeof r));
    uint32_t bad[B_N];memcpy(bad,ac,sizeof bad);bad[1]=bad[0];CHECK(r_admit(&c,g,&r,0,bad,&id)==PC_CONFLICT&&id==99&&!memcmp(&r,&before,sizeof r));
    memcpy(bad,ac,sizeof bad);bad[0]=unused;CHECK(r_admit(&c,g,&r,0,bad,&id)==R_GEOMETRY&&id==99&&!memcmp(&r,&before,sizeof r));
    bad[0]=GD_CAPACITY;CHECK(r_admit(&c,g,&r,0,bad,&id)==R_GEOMETRY&&id==99&&!memcmp(&r,&before,sizeof r));
    memcpy(bad,ac,sizeof bad);bad[4]=0;CHECK(r_admit(&c,g,&r,0,bad,&id)==PC_INVALID&&id==99&&!memcmp(&r,&before,sizeof r));
    m_arrow q={.src=0,.dst=1,.map={0,1,0,1}},j={.src=1,.dst=0,.map={0,2}},invalid={.src=0,.dst=1,.map={1,0,1,0}},identity;
    uint8_t prov[32]={1};uint32_t qe,je,ie,qw,jw,iw,cw; p_policy weak={PC_LAWS,M_UNITAL},strict={PC_LAWS,M_UNITAL|M_INJECTIVE|M_SURJECTIVE};
    CHECK(gd_arc_id(g,0,nb[0],&arc)==GD_OK); /* Physical neighbor exists, but proposed map is invalid. */
    CHECK(m_admit(&c.space,&invalid,prov,&id)==B_REFUTED&&id==99);
    CHECK(m_admit(&c.space,&q,prov,&qe)==PC_OK&&m_admit(&c.space,&j,prov,&je)==PC_OK);
    CHECK(m_identity(&c.space.objects,0,&identity)==PC_OK&&m_admit(&c.space,&identity,prov,&ie)==PC_OK);
    CHECK(p_direct(&c,qe,strict,&id)==P_DENIED&&id==99);
    CHECK(p_direct(&c,qe,weak,&qw)==PC_OK&&p_direct(&c,je,weak,&jw)==PC_OK&&p_direct(&c,ie,strict,&iw)==PC_OK&&p_compose(&c,qw,jw,weak,&cw)==PC_OK);
    r_projection p={0},sentinel={.count=99};CHECK(r_project(&c,g,&r,ai,bi,qw,&p)==PC_OK&&p.count==4);
    CHECK(p.pairs[0].from==0&&p.pairs[0].to==far&&p.pairs[0].arc==GD_NONE&&p.pairs[2].to==far);
    CHECK(r_project(&c,g,&r,ai,ci,iw,&p)==PC_OK&&p.count==4&&p.pairs[0].to==cv[0]&&p.pairs[0].arc!=GD_NONE);
    CHECK(r_project(&c,g,&r,ai,ai,iw,&p)==PC_OK&&p.pairs[0].arc==GD_NONE);
    CHECK(r_project(&c,g,&r,ai,ci,cw,&p)==PC_OK&&p.pairs[1].to==cv[2]);
    p=sentinel;CHECK(r_project(&c,g,&r,ai,di,iw,&p)==PC_INVALID&&!memcmp(&p,&sentinel,sizeof p));
    CHECK(r_project(&c,g,&r,ai,bi,99,&p)==PC_MISSING&&!memcmp(&p,&sentinel,sizeof p));
    c.witness[qw].provenance[0]^=1;CHECK(r_project(&c,g,&r,ai,bi,qw,&p)==P_LINEAGE&&!memcmp(&p,&sentinel,sizeof p));c.witness[qw].provenance[0]^=1;
    c.space.objects.forms.keys[0].bytes[8]^=1;CHECK(r_project(&c,g,&r,ai,bi,qw,&p)==R_STALE&&!memcmp(&p,&sentinel,sizeof p));c.space.objects.forms.keys[0].bytes[8]^=1;
    c.space.objects.interp[0].value.provenance[0]^=1;CHECK(r_project(&c,g,&r,ai,bi,qw,&p)==R_STALE&&!memcmp(&p,&sentinel,sizeof p));c.space.objects.interp[0].value.provenance[0]^=1;
    r.placements[ai].vertex[0]=far;CHECK(r_project(&c,g,&r,ai,bi,qw,&p)==R_GEOMETRY&&!memcmp(&p,&sentinel,sizeof p));r=before;
    /* Capacity and refusal atomicity. Use disjoint vertices outside existing placements. */
    uint32_t next=1000;for(unsigned i=0;i<r.count;i++)for(unsigned j=0;j<r.placements[i].interpretation.n;j++)if(next<=r.placements[i].vertex[j])next=r.placements[i].vertex[j]+1;while(r.count<R_CAP){uint32_t vs[2]={next,next+1};next+=2;CHECK(r_codes(g,vs,2,bc)&&r_admit(&c,g,&r,1,bc,&id)==PC_OK);}
    before=r;uint32_t vs[2]={next,next+1};id=99;CHECK(r_codes(g,vs,2,bc)&&r_admit(&c,g,&r,1,bc,&id)==PC_LIMIT&&id==99&&!memcmp(&r,&before,sizeof r));
    CHECK(r_validate(&c,g,&r)==PC_OK);
    printf("PC_R2_SELFTEST=PASS CHECKS=%u PLACEMENT_BYTES=%zu CORE_BYTES=%zu PLACEMENT_CAP=%u GD_PAYLOAD_BYTES=%zu\n",checks,sizeof r,sizeof c,R_CAP,payload);
    printf("VERTEX_ROUNDTRIPS=%u ARC_ROUNDTRIPS=%u\n",GD_VERTICES,GD_ARCS);
    puts("NONEDGE_VALID_MORPHISM=PASS NEIGHBOR_INVALID_MORPHISM=REJECTED MULTIPLE_REALIZATIONS=PASS STALE_BINDING=REJECTED AUTHORITY=NONE TRANSPORT=NONE RESIDENCY=NONE");result=0;
done:gd_destroy(g);return result;
}
