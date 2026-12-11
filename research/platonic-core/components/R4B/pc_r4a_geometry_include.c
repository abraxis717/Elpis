/* SPDX-License-Identifier: Apache-2.0 */
/* DEV structural codec, no runtime, registration, queue, evidence or commit path. */
#include "pc_r2_test_include.c"
#undef CHECK
#include "elpis/sha256.h"
enum { S_REQ=56,S_RES=192,S_HELLO=1,S_READ=2,S_PROPOSE=3,S_FRAME=20,S_STALE=21 };
typedef struct { b_registry objects; p_policy policy; uint8_t scope[32],digest[32]; } s_view;
static void s_hash(const char *domain,const uint8_t *p,size_t n,uint8_t out[32]){
    elpis_sha256_ctx h;elpis_sha256_init(&h);elpis_sha256_update(&h,domain,strlen(domain));elpis_sha256_update(&h,p,n);elpis_sha256_final(&h,out);
}
static int s_key(const pc_key *k){
    const uint8_t *p=k->bytes;pc_form f={.ns=get32(p+4),.symbol=get32(p+8),.arity=get32(p+12),.result=get32(p+32),.laws=get32(p+36)};
    for(unsigned i=0;i<PC_ARITY;i++)f.args[i]=get32(p+16+4*i);
    pc_key q;return encode(&f,&q)==PC_OK&&identical(k,&q)&&f.arity==2&&f.args[0]==f.result&&f.args[1]==f.result;
}
/* Trusted owner makes immutable copy of the interpreted form catalogue only.
 * Scope supplied by owner, not model. No edges, locators, evidence or mutable pointers. */
static int s_open(const b_registry *r,p_policy policy,const uint8_t scope[32],s_view *out){
    if(!r||!scope||!out||!nonzero(scope,32)||r->forms.count>PC_CAP||policy.laws&~PC_LAWS||policy.flags&~7u)return PC_INVALID;
    s_view v={0};v.policy=policy;memcpy(v.scope,scope,32);v.objects.forms.count=r->forms.count;
    elpis_sha256_ctx h;elpis_sha256_init(&h);static const char d[]="elpis.platonic.view.v1";
    elpis_sha256_update(&h,d,sizeof d-1);elpis_sha256_update(&h,scope,32);
    uint8_t header[6]={policy.laws,policy.flags};put32(header+2,r->forms.count);elpis_sha256_update(&h,header,sizeof header);
    for(unsigned i=0;i<r->forms.count;i++){
        const pc_key *k=&r->forms.keys[i];const b_interp *b=&r->interp[i];
        if(!s_key(k)||object(r,i)!=PC_OK||b->present!=1||b->verified!=laws(&b->value)||b->refuted!=(PC_LAWS&~b->verified))return PC_INVALID;
        for(unsigned j=0;j<i;j++)if(!memcmp(k->bytes+4,r->forms.keys[j].bytes+4,8))return PC_CONFLICT;
        v.objects.forms.keys[i]=*k;v.objects.interp[i]=*b;
        elpis_sha256_update(&h,k->bytes,PC_WIRE);elpis_sha256_update(&h,&b->value.n,1);
        elpis_sha256_update(&h,b->value.table,64);elpis_sha256_update(&h,b->value.provenance,32);
    }
    elpis_sha256_final(&h,v.digest);*out=v;return PC_OK;
}
/* Exactly one fixed-size request. Malformed/stale frames leave response untouched.
 * Semantic refusal is a typed response, never a successful proposal commitment.
 * Caller's buffers valid/disjoint from trusted view. No allocation or side effects. */
static int s_dispatch(const s_view *v,const uint8_t *q,size_t n,uint8_t *out,size_t cap){
    if(!v||!q||!out||n!=S_REQ||cap!=S_RES||memcmp(q,"PCQ1",4)||nonzero(q+5,3))return S_FRAME;
    unsigned opcode=q[4];uint32_t a=get32(q+40),b=get32(q+44);
    if(opcode<S_HELLO||opcode>S_PROPOSE)return S_FRAME;
    if(opcode==S_HELLO){if(nonzero(q+8,48))return S_FRAME;}
    else{if(opcode==S_READ&&nonzero(q+44,12))return S_FRAME;if(memcmp(q+8,v->digest,32))return S_STALE;}
    uint8_t r[S_RES]={0};memcpy(r,"PCR1",4);r[4]=(uint8_t)opcode;memcpy(r+8,v->digest,32);
    if(opcode==S_HELLO){put32(r+40,v->objects.forms.count);r[44]=v->policy.laws;r[45]=v->policy.flags;}
    else if(opcode==S_READ){
        int rc=object(&v->objects,a);r[5]=(uint8_t)rc;
        if(!rc){const b_interp *i=&v->objects.interp[a];memcpy(r+40,v->objects.forms.keys[a].bytes,40);r[80]=i->value.n;r[81]=i->verified;r[82]=i->refuted;memcpy(r+84,i->value.table,64);memcpy(r+148,i->value.provenance,32);}
    }else{
        m_arrow f={.src=a,.dst=b};memcpy(f.map,q+48,8);
        int rc=p_check(&v->objects,&f,v->policy);r[5]=(uint8_t)rc;
        if(!rc){uint8_t flags=0;rc=m_verify(&v->objects,&f,&flags);if(rc)return rc;
            put32(r+40,a);put32(r+44,b);memcpy(r+48,f.map,8);r[56]=flags;r[57]=v->policy.laws;r[58]=v->policy.flags;
            s_hash("elpis.platonic.inert-proposal.v1",q,S_REQ,r+64);
        }
    }
    memcpy(out,r,sizeof r);return PC_OK;
}
static void s_request(uint8_t q[S_REQ],unsigned op,const s_view *v,uint32_t a,uint32_t b,const uint8_t map[8]){
    memset(q,0,S_REQ);memcpy(q,"PCQ1",4);q[4]=(uint8_t)op;
    if(op!=S_HELLO){memcpy(q+8,v->digest,32);put32(q+40,a);put32(q+44,b);if(map)memcpy(q+48,map,8);}
}
static void s_hex(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)printf("%02x",p[i]);}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}checks++;}while(0)
static int pc_r4a_parent_selftest(void){
    unsigned checks=0,passed=0,denied=0,refuted=0; p_core c={0};s_view v={0},old={0},other={0};uint8_t scope[32]={9},q[S_REQ],r[S_RES],sent[S_RES],map[8]={0,1,0,1};memset(sent,0xa5,sizeof sent);
    CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK&&add_object(&c.space.objects,2,cyclic(2))==PC_OK);
    p_core before=c;CHECK(s_open(&c.space.objects,(p_policy){7,4},scope,&v)==PC_OK);old=v;
    s_request(q,S_HELLO,&v,0,0,NULL);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&get32(r+40)==2&&r[44]==7&&r[45]==4&&!memcmp(r+8,v.digest,32));
    s_request(q,S_READ,&v,0,0,NULL);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==0&&r[80]==4&&r[81]==7&&r[82]==0&&!memcmp(r+40,c.space.objects.forms.keys[0].bytes,40)&&!memcmp(r+84,c.space.objects.interp[0].value.table,64)&&r[148]==1);
    s_request(q,S_PROPOSE,&v,0,1,map);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==0&&r[56]==(M_SURJECTIVE|M_UNITAL)&&nonzero(r+64,32));
    printf("VECTOR VIEW=");s_hex(v.digest,32);printf(" REQUEST=");s_hex(q,sizeof q);printf(" PROPOSAL=");s_hex(r+64,32);puts("");
    uint8_t replay[S_RES];CHECK(s_dispatch(&v,q,sizeof q,replay,sizeof replay)==PC_OK&&!memcmp(r,replay,sizeof r));
    CHECK(!memcmp(&c,&before,sizeof c)&&!memcmp(&v,&old,sizeof v));
    for(size_t n=0;n<S_REQ;n++){memcpy(r,sent,sizeof r);CHECK(s_dispatch(&v,q,n,r,sizeof r)==S_FRAME&&!memcmp(r,sent,sizeof r));}
    CHECK(s_dispatch(&v,q,S_REQ+1,r,sizeof r)==S_FRAME);CHECK(s_dispatch(&v,q,S_REQ,r,S_RES-1)==S_FRAME);
    q[5]=1;CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==S_FRAME&&!memcmp(r,sent,sizeof r));q[5]=0;
    for(unsigned op=0;op<256;op++)if(op<1||op>3){q[4]=(uint8_t)op;CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==S_FRAME&&!memcmp(r,sent,sizeof r));}
    q[4]=S_PROPOSE;
    scope[0]=10;CHECK(s_open(&c.space.objects,(p_policy){7,4},scope,&other)==PC_OK&&memcmp(v.digest,other.digest,32));CHECK(s_dispatch(&other,q,sizeof q,r,sizeof r)==S_STALE&&!memcmp(r,sent,sizeof r));
    CHECK(s_open(&c.space.objects,(p_policy){7,7},scope,&other)==PC_OK);s_request(q,S_PROPOSE,&other,0,1,map);CHECK(s_dispatch(&other,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==P_DENIED&&!nonzero(r+40,S_RES-40));
    s_request(q,S_PROPOSE,&v,99,1,map);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_MISSING&&!nonzero(r+40,S_RES-40));
    s_request(q,S_READ,&v,UINT32_MAX,0,NULL);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_MISSING);
    map[7]=1;s_request(q,S_PROPOSE,&v,0,1,map);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_INVALID&&!nonzero(r+40,S_RES-40));map[7]=0;
    /* Old snapshot owns copies; a trusted catalogue extension never changes it. */
    CHECK(add_object(&c.space.objects,3,cyclic(3))==PC_OK);scope[0]=9;CHECK(s_open(&c.space.objects,(p_policy){7,4},scope,&other)==PC_OK&&memcmp(other.digest,v.digest,32));
    s_request(q,S_READ,&v,2,0,NULL);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==PC_MISSING);CHECK(s_dispatch(&other,q,sizeof q,r,sizeof r)==S_STALE);
    CHECK(!memcmp(&v,&old,sizeof v));
    /* Exhaustively compare model-supplied maps and trusted policies to independent bit-table oracle. */
    memset(&c,0,sizeof c);for(unsigned a=0;a<16;a++)CHECK(add_object(&c.space.objects,a+1,binary(a))==PC_OK);before=c;
    for(unsigned l=0;l<8;l++)for(unsigned m=0;m<8;m++){
        CHECK(s_open(&c.space.objects,(p_policy){(uint8_t)l,(uint8_t)m},scope,&v)==PC_OK);old=v;
        for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned f=0;f<4;f++){
            uint8_t z[8]={(uint8_t)(f&1),(uint8_t)(f>>1)};unsigned flags=(f==1||f==2)?3:0;int u=bitunit(a),w=bitunit(b);if(u>=0&&w>=0&&((f>>u)&1u)==(unsigned)w)flags|=4;
            unsigned expected=!oracle(a,b,f)?B_REFUTED:((bitlaws(a)&bitlaws(b)&l)==l&&(flags&m)==m)?PC_OK:P_DENIED;
            s_request(q,S_PROPOSE,&v,a,b,z);CHECK(s_dispatch(&v,q,sizeof q,r,sizeof r)==PC_OK&&r[5]==expected&&r[4]==S_PROPOSE&&!memcmp(r+8,v.digest,32));
            if(!expected){CHECK(r[56]==flags&&get32(r+40)==a&&get32(r+44)==b&&!memcmp(r+48,z,8)&&nonzero(r+64,32));passed++;}
            else{CHECK(!nonzero(r+40,S_RES-40));if(expected==P_DENIED)denied++;else refuted++;}
        }CHECK(!memcmp(&v,&old,sizeof v));
    }CHECK(!memcmp(&c,&before,sizeof c));CHECK(passed==1376&&denied==17056&&refuted==47104);
    /* Single-byte mutation fuzz of a valid request; no view writes. */
    CHECK(s_open(&c.space.objects,(p_policy){0,0},scope,&v)==PC_OK);old=v;s_request(q,S_PROPOSE,&v,0,0,NULL);uint8_t base[S_REQ];memcpy(base,q,sizeof q);
    unsigned fuzz=0;for(unsigned i=0;i<S_REQ;i++)for(unsigned b=0;b<256;b++)if(b!=base[i]){memcpy(q,base,sizeof q);q[i]=(uint8_t)b;memcpy(r,sent,sizeof r);int rc=s_dispatch(&v,q,sizeof q,r,sizeof r);CHECK(rc==PC_OK||rc==S_FRAME||rc==S_STALE);CHECK(rc==PC_OK?!memcmp(r,"PCR1",4):!memcmp(r,sent,sizeof r));fuzz++;}
    CHECK(!memcmp(&v,&old,sizeof v)&&!memcmp(&c,&before,sizeof c));
    /* Corrupt trusted catalogue fails snapshot construction atomically. */
    c.space.objects.interp[0].verified^=1;CHECK(s_open(&c.space.objects,(p_policy){0,0},scope,&v)==PC_INVALID&&!memcmp(&v,&old,sizeof v));
    printf("PC_R4A_SELFTEST=PASS CHECKS=%u POLICY_CASES=%u VALID_INERT=%u POLICY_DENIED=%u REFUTED=%u FUZZ=%u VIEW_BYTES=%zu REQUEST_BYTES=%u RESPONSE_BYTES=%u\n",checks,passed+denied+refuted,passed,denied,refuted,fuzz,sizeof v,S_REQ,S_RES);
    puts("SCOPE=ISOLATED_STRUCTURAL_CODEC AUTHORITY=NONE MUTATION=NONE MODEL_WIRE=UNCHANGED RUNTIMECORE=NOT_TESTED");return 0;
}
