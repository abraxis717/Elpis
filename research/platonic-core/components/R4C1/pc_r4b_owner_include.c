/* SPDX-License-Identifier: Apache-2.0 */
/* Immutable retrieval extension; no authority or implicit composition. */
#include "pc_r4a_geometry_include.c"
#undef CHECK
#include "pc_binding_digest.inc"
enum { T_HELLO=1,T_FORM=2,T_WITNESS=4,T_PLACEMENT=5,T_FIND=6,T_PROJECT=7,T_WROW=92,T_PROW=72 };
typedef struct { s_view forms; uint32_t nw,np; uint8_t witness[P_CAP][T_WROW],placement[R_CAP][T_PROW],digest[32]; } t_view;
/* Canonical witness row: endpoints, kind/laws/policy/actual flags, map,
 * ordered parent ordinals (NONE for direct), provenance, node content digest. */
static int t_open(const p_core *c,const gd_index *g,const r_registry *p,p_policy policy,const uint8_t scope[32],t_view *out){
    if(!c||!g||!p||!out)return PC_INVALID;
    t_view v={0};int rc=s_open(&c->space.objects,policy,scope,&v.forms);if(rc)return rc;
    rc=p_replay(c,c->count);if(rc)return rc;rc=r_validate(c,g,p);if(rc)return rc;
    v.nw=c->count;v.np=p->count;const b_registry *b=&c->space.objects;
    for(uint32_t i=0;i<v.nw;i++){
        const p_witness *w=&c->witness[i];uint8_t *r=v.witness[i],flags=0;
        rc=m_verify(b,&w->arrow,&flags);if(rc)return rc;
        put32(r,w->arrow.src);put32(r+4,w->arrow.dst);r[8]=w->kind;r[9]=w->policy.laws;r[10]=w->policy.flags;r[11]=flags;memcpy(r+12,w->arrow.map,8);
        put32(r+20,w->kind==P_DIRECT?UINT32_MAX:w->first);put32(r+24,w->kind==P_DIRECT?UINT32_MAX:w->second);memcpy(r+28,w->provenance,32);
        elpis_sha256_ctx h;elpis_sha256_init(&h);static const char d[]="elpis.platonic.witness.node.v1";elpis_sha256_update(&h,d,sizeof d-1);
        elpis_sha256_update(&h,r+8,3);b4_form(&h,&b->forms.keys[w->arrow.src],&b->interp[w->arrow.src].value);b4_form(&h,&b->forms.keys[w->arrow.dst],&b->interp[w->arrow.dst].value);
        elpis_sha256_update(&h,r+12,8);
        if(w->kind==P_DIRECT)elpis_sha256_update(&h,r+28,32);else{elpis_sha256_update(&h,v.witness[w->first]+60,32);elpis_sha256_update(&h,v.witness[w->second]+60,32);}
        elpis_sha256_final(&h,r+60);
    }
    for(uint32_t i=0;i<v.np;i++){
        const r_placement *x=&p->placements[i];uint8_t *r=v.placement[i];put32(r,x->slot);r[4]=x->interpretation.n;
        for(unsigned j=0;j<B_N;j++){put32(r+8+4*j,x->code[j]);put32(r+40+4*j,x->vertex[j]);}
    }
    elpis_sha256_ctx h;elpis_sha256_init(&h);static const char d[]="elpis.platonic.retrieval-view.v1";elpis_sha256_update(&h,d,sizeof d-1);elpis_sha256_update(&h,v.forms.digest,32);
    b4_u32(&h,v.nw);b4_u32(&h,v.np);for(uint32_t i=0;i<v.nw;i++)elpis_sha256_update(&h,v.witness[i],T_WROW);for(uint32_t i=0;i<v.np;i++)elpis_sha256_update(&h,v.placement[i],T_PROW);
    elpis_sha256_final(&h,v.digest);*out=v;return PC_OK;
}
/* Caller supplies the same pinned immutable geometry; no state or handles.
 * Projection checks diagnostic arcs; no adjacency-based witness discovery. */
static int t_project(const t_view *v,const gd_index *g,uint32_t a,uint32_t b,uint32_t w,uint8_t *r){
    if(a>=v->np||b>=v->np||w>=v->nw)return PC_MISSING;
    const uint8_t *s=v->placement[a],*d=v->placement[b],*f=v->witness[w];
    if(get32(s)!=get32(f)||get32(d)!=get32(f+4))return PC_INVALID;
    uint8_t tmp[4+12*B_N]={0};put32(tmp,s[4]);
    for(unsigned i=0;i<s[4];i++){
        unsigned j=f[12+i];uint32_t u=get32(s+40+4*i),z=get32(d+40+4*j),arc=GD_NONE,k,l;
        if(gd_resolve_code(g,get32(s+8+4*i),&k)!=GD_OK||k!=u||gd_resolve_code(g,get32(d+8+4*j),&l)!=GD_OK||l!=z)return R_GEOMETRY;
        gd_status st=gd_arc_id(g,u,z,&arc);if(st==GD_NONEDGE)arc=GD_NONE;else if(st!=GD_OK||gd_arc_endpoints(g,arc,&k,&l)!=GD_OK||k!=u||l!=z)return R_GEOMETRY;
        put32(tmp+4+12*i,u);put32(tmp+8+12*i,z);put32(tmp+12+12*i,arc);
    }
    memcpy(r,tmp,sizeof tmp);return PC_OK;
}
static int t_dispatch(const t_view *v,const gd_index *g,const uint8_t *q,size_t n,uint8_t *out,size_t cap){
    if(!v||!g||!q||!out||n!=S_REQ||cap!=S_RES||memcmp(q,"PCQ2",4)||nonzero(q+5,3))return S_FRAME;
    unsigned op=q[4];uint32_t a=get32(q+40),b=get32(q+44),c=get32(q+48);
    if(op==T_HELLO){if(nonzero(q+8,48))return S_FRAME;}
    else if(op==T_FORM||op==T_WITNESS||op==T_PLACEMENT){if(nonzero(q+44,12))return S_FRAME;}
    else if(op==T_FIND||op==T_PROJECT){if(nonzero(q+52,4))return S_FRAME;}
    else return S_FRAME;
    if(op!=T_HELLO&&memcmp(q+8,v->digest,32))return S_STALE;
    uint8_t r[S_RES]={0};memcpy(r,"PCR2",4);r[4]=(uint8_t)op;memcpy(r+8,v->digest,32);int rc=PC_OK;
    if(op==T_HELLO){put32(r+40,v->forms.objects.forms.count);put32(r+44,v->nw);put32(r+48,v->np);memcpy(r+52,v->forms.digest,32);r[84]=v->forms.policy.laws;r[85]=v->forms.policy.flags;}
    else if(op==T_FORM){uint8_t oldq[S_REQ],oldr[S_RES];s_request(oldq,S_READ,&v->forms,a,0,NULL);rc=s_dispatch(&v->forms,oldq,sizeof oldq,oldr,sizeof oldr);if(rc)return rc;rc=oldr[5];if(!rc)memcpy(r+40,oldr+40,S_RES-40);}
    else if(op==T_WITNESS){if(a>=v->nw)rc=PC_MISSING;else memcpy(r+40,v->witness[a],T_WROW);}
    else if(op==T_PLACEMENT){if(a>=v->np)rc=PC_MISSING;else memcpy(r+40,v->placement[a],T_PROW);}
    else if(op==T_FIND){
        if(a>=v->forms.objects.forms.count||b>=v->forms.objects.forms.count)rc=PC_MISSING;
        else if(c>v->nw)rc=PC_INVALID;
        else{rc=PC_MISSING;for(uint32_t i=c;i<v->nw;i++)if(get32(v->witness[i])==a&&get32(v->witness[i]+4)==b){put32(r+40,i);put32(r+44,i+1);rc=PC_OK;break;}}
    }else rc=t_project(v,g,a,b,c,r+40);
    r[5]=(uint8_t)rc;memcpy(out,r,sizeof r);return PC_OK;
}
static void t_request(uint8_t q[S_REQ],unsigned op,const t_view *v,uint32_t a,uint32_t b,uint32_t c){memset(q,0,S_REQ);memcpy(q,"PCQ2",4);q[4]=(uint8_t)op;if(op!=T_HELLO){memcpy(q+8,v->digest,32);put32(q+40,a);put32(q+44,b);put32(q+48,c);}}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r4b_parent_selftest(void){
    if(pc_r4a_parent_selftest())return 1;
    unsigned checks=0,fuzz=0,searches=0,projections=0;int result=1;gd_index *g=NULL;p_core c={0},before;r_registry p={0},pb;t_view v={0},old={0},next={0};
    uint8_t scope[32]={9},prov[32]={3},q[S_REQ],r[S_RES],sent[S_RES],base[S_REQ];memset(sent,0xa5,sizeof sent);
    CHECK(gd_create(&g)==GD_OK&&g);CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    m_arrow f={.src=0,.dst=1,.map={0,1,0,1}},j={.src=1,.dst=0,.map={0,2}},identity;uint32_t e,fw,jw,iw,cw,dup;
    p_policy policy={7,4},strict={7,7};
    CHECK(m_admit(&c.space,&f,prov,&e)==PC_OK&&p_direct(&c,e,policy,&fw)==PC_OK);
    CHECK(m_admit(&c.space,&j,prov,&e)==PC_OK&&p_direct(&c,e,policy,&jw)==PC_OK);
    CHECK(m_identity(&c.space.objects,0,&identity)==PC_OK&&m_admit(&c.space,&identity,prov,&e)==PC_OK&&p_direct(&c,e,strict,&iw)==PC_OK);
    CHECK(p_compose(&c,fw,jw,policy,&cw)==PC_OK&&p_direct(&c,c.witness[fw].first,policy,&dup)==PC_OK);
    uint32_t nb[6],nn=0,far=GD_NONE,arc;CHECK(gd_neighbors(g,0,nb,&nn)==GD_OK&&nn>0);
    for(uint32_t i=1;i<GD_VERTICES;i++)if(gd_arc_id(g,0,i,&arc)==GD_NONEDGE&&i!=nb[0]){far=i;break;}
    CHECK(far!=GD_NONE);uint32_t av[4]={0},bv[2]={far,nb[0]},dv[4]={0},an=1,dn=0;
    for(uint32_t i=1;i<GD_VERTICES&&(an<4||dn<4);i++)if(i!=far&&i!=nb[0]){if(an<4)av[an++]=i;else dv[dn++]=i;}
    uint32_t ac[B_N],bc[B_N],dc[B_N],a,b,d;CHECK(an==4&&dn==4&&r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc)&&r_codes(g,dv,4,dc));
    CHECK(r_admit(&c,g,&p,0,ac,&a)==PC_OK&&r_admit(&c,g,&p,1,bc,&b)==PC_OK&&r_admit(&c,g,&p,0,dc,&d)==PC_OK);
    before=c;pb=p;CHECK(t_open(&c,g,&p,policy,scope,&v)==PC_OK);old=v;
    CHECK(!memcmp(&c,&before,sizeof c)&&!memcmp(&p,&pb,sizeof p));
    t_request(q,T_HELLO,&v,0,0,0);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&get32(r+40)==2&&get32(r+44)==5&&get32(r+48)==3&&!memcmp(r+52,v.forms.digest,32));
    t_request(q,T_FORM,&v,0,0,0);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&r[80]==4&&!memcmp(r+40,c.space.objects.forms.keys[0].bytes,40));
    t_request(q,T_WITNESS,&v,cw,0,0);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&r[48]==P_COMPOSED&&get32(r+60)==fw&&get32(r+64)==jw&&!memcmp(r+100,v.witness[cw]+60,32));
    CHECK(!memcmp(v.witness[fw]+60,v.witness[dup]+60,32));
    CHECK(memcmp(v.witness[fw]+60,v.witness[cw]+60,32));
    t_request(q,T_PLACEMENT,&v,b,0,0);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&get32(r+40)==1&&r[44]==2&&get32(r+48)==bc[0]&&get32(r+80)==far);
    printf("R4B_VECTOR VIEW=");s_hex(v.digest,32);printf(" FORMS=");s_hex(v.forms.digest,32);printf(" DIRECT=");s_hex(v.witness[fw]+60,32);printf(" COMPOSED=");s_hex(v.witness[cw]+60,32);puts("");
    /* Independent encoder consumes only fixture placement codes/vertices. */
    printf("PLACEMENTS");for(unsigned k=0;k<3;k++){const r_placement *x=&p.placements[k];for(unsigned z=0;z<x->interpretation.n;z++)printf(" %u:%u",x->code[z],x->vertex[z]);}puts("");
    for(uint32_t src=0;src<2;src++)for(uint32_t dst=0;dst<2;dst++)for(uint32_t cur=0;cur<=v.nw;cur++){
        uint32_t want=UINT32_MAX;for(uint32_t i=cur;i<c.count;i++)if(c.witness[i].arrow.src==src&&c.witness[i].arrow.dst==dst){want=i;break;}
        t_request(q,T_FIND,&v,src,dst,cur);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK);CHECK(want==UINT32_MAX?(r[5]==PC_MISSING&&!nonzero(r+40,S_RES-40)):(!r[5]&&get32(r+40)==want&&get32(r+44)==want+1));searches++;
    }
    for(uint32_t x=0;x<p.count;x++)for(uint32_t y=0;y<p.count;y++)for(uint32_t w=0;w<c.count;w++){
        r_projection ref={0};int rc=r_project(&c,g,&p,x,y,w,&ref);t_request(q,T_PROJECT,&v,x,y,w);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==rc);
        if(!rc){CHECK(get32(r+40)==ref.count);for(unsigned i=0;i<ref.count;i++){CHECK(get32(r+44+12*i)==ref.pairs[i].from&&get32(r+48+12*i)==ref.pairs[i].to&&get32(r+52+12*i)==ref.pairs[i].arc);}}
        else {CHECK(!nonzero(r+40,S_RES-40));}projections++;
    }
    /* Nonedge and self are diagnostic NONE, not semantic refusal. */
    t_request(q,T_PROJECT,&v,a,b,fw);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&get32(r+52)==GD_NONE);
    t_request(q,T_PROJECT,&v,a,a,iw);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&get32(r+52)==GD_NONE);
    /* Coherent alternative realization, same typed map, genuine physical arc. */
    p.placements[b].code[0]=bc[1];p.placements[b].code[1]=bc[0];p.placements[b].vertex[0]=bv[1];p.placements[b].vertex[1]=bv[0];
    CHECK(t_open(&c,g,&p,policy,scope,&next)==PC_OK&&memcmp(next.digest,v.digest,32));
    t_request(q,T_PROJECT,&next,a,b,fw);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&get32(r+48)==nb[0]&&get32(r+52)!=GD_NONE);p=pb;
    /* Same map under same policy, different derivation has different content identity. */
    uint32_t weakid,derived;CHECK(p_direct(&c,c.witness[iw].first,policy,&weakid)==PC_OK&&p_compose(&c,weakid,fw,policy,&derived)==PC_OK);
    CHECK(t_open(&c,g,&p,policy,scope,&next)==PC_OK&&m_equal(&c.witness[fw].arrow,&c.witness[derived].arrow)&&memcmp(next.witness[fw]+60,next.witness[derived]+60,32));c=before;
    /* Maximum placement capacity: enumerate disjoint two-element realizations. */
    for(uint32_t x=1000;p.count<R_CAP;x+=2){uint32_t pair[2]={x,x+1},codes[B_N];int occupied=0;for(unsigned i=0;i<pb.count;i++)for(unsigned k=0;k<pb.placements[i].interpretation.n;k++)if(pb.placements[i].vertex[k]==x||pb.placements[i].vertex[k]==x+1)occupied=1;if(occupied)continue;CHECK(r_codes(g,pair,2,codes)&&r_admit(&c,g,&p,1,codes,&e)==PC_OK);}
    CHECK(t_open(&c,g,&p,policy,scope,&next)==PC_OK&&next.np==R_CAP&&memcmp(next.digest,v.digest,32));
    for(uint32_t x=0;x<R_CAP;x++){t_request(q,T_PLACEMENT,&next,x,0,0);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&get32(r+40)==p.placements[x].slot&&get32(r+48)==p.placements[x].code[0]);}
    p=pb;

    while(c.count<P_CAP)CHECK(p_direct(&c,c.witness[fw].first,policy,&e)==PC_OK);
    CHECK(t_open(&c,g,&p,policy,scope,&next)==PC_OK&&memcmp(next.digest,v.digest,32));
    t_request(q,T_WITNESS,&v,P_CAP-1,0,0);memcpy(r,sent,sizeof r);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==S_STALE&&!memcmp(r,sent,sizeof r));CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_MISSING);
    uint32_t cursor=0,count=0;for(;;){t_request(q,T_FIND,&next,0,1,cursor);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==PC_OK);if(r[5]==PC_MISSING)break;CHECK(!r[5]&&get32(r+44)>cursor&&get32(r+40)<P_CAP);cursor=get32(r+44);count++;}CHECK(count==P_CAP-3);
    t_request(q,T_FIND,&next,0,1,P_CAP+1);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_INVALID);
    CHECK(!memcmp(&old,&v,sizeof v));
    /* Corruption refusal leaves existing output untouched. */
    c.witness[cw].first=cw;CHECK(t_open(&c,g,&p,policy,scope,&v)==P_LINEAGE&&!memcmp(&v,&old,sizeof v));c=before;
    p.placements[a].vertex[0]=far;CHECK(t_open(&c,g,&p,policy,scope,&v)==R_GEOMETRY&&!memcmp(&v,&old,sizeof v));p=pb;
    scope[0]=10;CHECK(t_open(&c,g,&p,policy,scope,&next)==PC_OK&&memcmp(next.digest,v.digest,32));scope[0]=9;
    CHECK(t_open(&c,g,&p,strict,scope,&next)==PC_OK&&memcmp(next.digest,v.digest,32));
    t_request(q,T_WITNESS,&next,fw,0,0);CHECK(t_dispatch(&next,g,q,sizeof q,r,sizeof r)==PC_OK&&!r[5]&&r[50]==M_UNITAL); /* historical policy, not eligibility */
    /* Explicitly reject proposal/unknown opcodes, malformed framing and stale snapshot. */
    t_request(q,T_PROJECT,&v,a,b,fw);memcpy(base,q,sizeof q);
    for(unsigned i=0;i<S_REQ;i++)for(unsigned x=0;x<256;x++)if(x!=base[i]){memcpy(q,base,sizeof q);q[i]=(uint8_t)x;memcpy(r,sent,sizeof r);int rc=t_dispatch(&v,g,q,sizeof q,r,sizeof r);CHECK(rc==PC_OK||rc==S_FRAME||rc==S_STALE);CHECK(rc==PC_OK?!memcmp(r,"PCR2",4):!memcmp(r,sent,sizeof r));fuzz++;}
    for(size_t n=0;n<S_REQ;n++){memcpy(r,sent,sizeof r);CHECK(t_dispatch(&v,g,base,n,r,sizeof r)==S_FRAME&&!memcmp(r,sent,sizeof r));}
    memcpy(r,sent,sizeof r);CHECK(t_dispatch(&v,g,base,S_REQ+1,r,sizeof r)==S_FRAME&&t_dispatch(&v,g,base,S_REQ,r,S_RES-1)==S_FRAME&&!memcmp(r,sent,sizeof r));
    t_request(q,S_PROPOSE,&v,0,1,0);CHECK(t_dispatch(&v,g,q,sizeof q,r,sizeof r)==S_FRAME&&!memcmp(r,sent,sizeof r));
    CHECK(!memcmp(&v,&old,sizeof v)&&!memcmp(&c,&before,sizeof c)&&!memcmp(&p,&pb,sizeof p));
    printf("PC_R4B_SELFTEST=PASS CHECKS=%u SEARCH_CASES=%u PROJECT_CASES=%u FUZZ=%u VIEW_BYTES=%zu WITNESS_CAP=%u PLACEMENT_CAP=%u\n",checks,searches,projections,fuzz,sizeof v,P_CAP,R_CAP);
    puts("SCOPE=ISOLATED_RETRIEVAL_CODEC AUTHORITY=NONE MUTATION=NONE MODEL_WIRE=UNCHANGED RUNTIMECORE=NOT_TESTED");result=0;
done:gd_destroy(g);return result;
}
