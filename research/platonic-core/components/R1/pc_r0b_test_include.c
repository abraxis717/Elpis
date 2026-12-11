/* SPDX-License-Identifier: Apache-2.0
 * DEV only. The finite interpretation and its provenance are caller supplied;
 * neither an external proof nor evidence authority is inferred from them. */
#define main pc_r0_parent_selftest
#include "pc_r0.c"
#undef main
#undef CHECK

enum { B_N=8, B_REL=128, B_UNSUPPORTED=5, B_REFUTED=6 };
typedef struct { uint8_t n, table[B_N*B_N], provenance[32]; } b_input;
typedef struct { uint8_t present, verified, refuted; b_input value; } b_interp;
typedef struct { uint32_t lo,hi; uint8_t map[B_N], provenance[32]; } b_relation;
typedef struct { pc_registry forms; b_interp interp[PC_CAP]; b_relation rel[B_REL]; uint32_t count; } b_registry;
static int nonzero(const uint8_t *p,size_t n){for(size_t i=0;i<n;i++)if(p[i])return 1;return 0;}
static unsigned op(const b_input *v,unsigned a,unsigned b){return v->table[a*v->n+b];}
static int valid(const b_input *v){
    if(!v||!v->n||v->n>B_N||!nonzero(v->provenance,32))return 0;
    unsigned n=v->n;for(unsigned i=0;i<B_N*B_N;i++)if(i<n*n?v->table[i]>=n:v->table[i]!=0)return 0;return 1;
}
static uint8_t laws(const b_input *v){
    unsigned n=v->n;uint8_t result=PC_ASSOC|PC_COMM;int identity=0;
    for(unsigned a=0;a<n;a++){
        int unit=1;for(unsigned b=0;b<n;b++){
            if(op(v,a,b)!=op(v,b,a))result&=(uint8_t)~PC_COMM;
            if(op(v,a,b)!=b||op(v,b,a)!=b)unit=0;
            for(unsigned c=0;c<n;c++)if(op(v,op(v,a,b),c)!=op(v,a,op(v,b,c)))result&=(uint8_t)~PC_ASSOC;
        }identity|=unit;
    }return result|(identity?PC_IDENTITY:0);
}
/* One immutable interpretation per form in this bounded experiment. Refuted
 * declarations remain visible; binding a table does not verify its provenance. */
static int bind(b_registry *r,uint32_t slot,const b_input *v){
    if(!r||r->forms.count>PC_CAP||!valid(v))return PC_INVALID;
    if(slot>=r->forms.count)return PC_MISSING;
    const uint8_t *p=r->forms.keys[slot].bytes;uint32_t t=get32(p+32);
    if(get32(p+12)!=2||get32(p+16)!=t||get32(p+20)!=t)return B_UNSUPPORTED;
    b_interp *i=&r->interp[slot];
    if(i->present)return !memcmp(&i->value,v,sizeof *v)?PC_OK:PC_CONFLICT;
    b_interp x={0};x.present=1;x.value=*v;x.verified=laws(v);x.refuted=(uint8_t)(PC_LAWS&~x.verified);*i=x;return PC_OK;
}
/* Exact finite-operation isomorphism: a total bijection preserving all n^2
 * products. NOT equality of nominal forms, types, or arbitrary interpretations.
 * Symmetric canonical storage; one witness per unordered pair, first accepted.
 * Alternative valid witnesses are checked and treated as idempotent, not stored. */
static int relate(b_registry *r,uint32_t a,uint32_t b,const uint8_t map[B_N],const uint8_t prov[32]){
    if(!r||!map||!prov||!nonzero(prov,32)||a==b||r->forms.count>PC_CAP||r->count>B_REL)return PC_INVALID;
    if(a>=r->forms.count||b>=r->forms.count)return PC_MISSING;
    if(!r->interp[a].present||!r->interp[b].present)return B_UNSUPPORTED;
    const b_input *x=&r->interp[a].value,*y=&r->interp[b].value;unsigned n=x->n;
    if(n!=y->n)return B_REFUTED;
    unsigned seen=0;uint8_t inverse[B_N]={0};
    for(unsigned i=0;i<B_N;i++){
        if(i>=n){if(map[i])return PC_INVALID;continue;}
        if(map[i]>=n||(seen&(1u<<map[i])))return PC_INVALID;
        seen|=1u<<map[i];inverse[map[i]]=(uint8_t)i;
    }
    for(unsigned i=0;i<n;i++)for(unsigned j=0;j<n;j++)if(map[op(x,i,j)]!=op(y,map[i],map[j]))return B_REFUTED;
    uint32_t lo=a<b?a:b,hi=a<b?b:a;
    for(uint32_t k=0;k<r->count;k++)if(r->rel[k].lo==lo&&r->rel[k].hi==hi)return PC_OK;
    if(r->count==B_REL)return PC_LIMIT;
    b_relation z={.lo=lo,.hi=hi};memcpy(z.map,a<b?map:inverse,B_N);memcpy(z.provenance,prov,32);r->rel[r->count++]=z;return PC_OK;
}
static int directly_related(const b_registry *r,uint32_t a,uint32_t b){
    if(!r||r->count>B_REL||r->forms.count>PC_CAP||a>=r->forms.count||b>=r->forms.count||a==b)return 0;
    for(uint32_t k=0;k<r->count;k++)if((r->rel[k].lo==a&&r->rel[k].hi==b)||(r->rel[k].lo==b&&r->rel[k].hi==a))return 1;
    return 0;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}checks++;}while(0)
static b_input cyclic(unsigned n){b_input v={.n=(uint8_t)n,.provenance={1}};for(unsigned i=0;i<n;i++)for(unsigned j=0;j<n;j++)v.table[i*n+j]=(uint8_t)((i+j)%n);return v;}
static pc_form form(unsigned id,unsigned t){pc_form f={.ns=1,.symbol=id,.arity=2,.args={t,t},.result=t,.laws=PC_LAWS};return f;}
static b_input binary(unsigned bits){b_input v={.n=2,.provenance={1}};for(unsigned i=0;i<4;i++)v.table[i]=(uint8_t)((bits>>i)&1);return v;}
static int pc_r0b_parent_selftest(void){
    if(pc_r0_parent_selftest())return 1;
    unsigned checks=0; b_registry r={0}, before={0}; uint32_t s=99;
    for(unsigned i=0;i<PC_CAP;i++){pc_form f=form(i+1,i+1);CHECK(admit(&r.forms,&f,&s)==PC_OK&&s==i);}
    uint8_t id[B_N]={0,1,2,3},perm[B_N]={1,2,3,0},rev[B_N]={3,0,1,2},prov[32]={9},zero[32]={0};
    b_input c=cyclic(4),p=c,v=c;for(unsigned i=0;i<4;i++)for(unsigned j=0;j<4;j++){p.table[perm[i]*4+perm[j]]=perm[op(&c,i,j)];v.table[i*4+j]=(uint8_t)(i^j);}
    CHECK(bind(&r,0,&c)==PC_OK&&r.interp[0].verified==PC_LAWS&&r.interp[0].refuted==0);
    CHECK(bind(&r,1,&p)==PC_OK&&bind(&r,2,&v)==PC_OK&&bind(&r,3,&c)==PC_OK);
    CHECK(!identical(&r.forms.keys[0],&r.forms.keys[1])&&!directly_related(&r,0,1));
    before=r;CHECK(relate(&r,0,1,id,prov)==B_REFUTED&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,0,2,id,prov)==B_REFUTED&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,0,4,id,prov)==B_UNSUPPORTED&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,0,1,perm,zero)==PC_INVALID&&!memcmp(&r,&before,sizeof r));
    uint8_t bad[B_N]={1,1,2,3};CHECK(relate(&r,0,1,bad,prov)==PC_INVALID&&!memcmp(&r,&before,sizeof r));
    bad[1]=0;bad[4]=1;CHECK(relate(&r,0,1,bad,prov)==PC_INVALID&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,1,0,rev,prov)==PC_OK&&r.count==1&&r.rel[0].lo==0&&r.rel[0].hi==1&&!memcmp(r.rel[0].map,perm,B_N));
    before=r;CHECK(relate(&r,0,1,perm,prov)==PC_OK&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,0,1,id,prov)==B_REFUTED&&!memcmp(&r,&before,sizeof r));
    CHECK(directly_related(&r,0,1)&&directly_related(&r,1,0)&&!directly_related(&r,0,2));
    CHECK(relate(&r,1,3,rev,prov)==PC_OK&&!directly_related(&r,0,3));
    before=r;CHECK(bind(&r,0,&v)==PC_CONFLICT&&!memcmp(&r,&before,sizeof r));
    CHECK(bind(&r,0,&c)==PC_OK&&!memcmp(&r,&before,sizeof r));
    c.provenance[0]=0;CHECK(bind(&r,4,&c)==PC_INVALID&&!memcmp(&r,&before,sizeof r));c=cyclic(4);c.table[16]=1;CHECK(bind(&r,4,&c)==PC_INVALID&&!memcmp(&r,&before,sizeof r));
    b_input left=cyclic(2);left.table[0]=left.table[1]=0;left.table[2]=left.table[3]=1;
    CHECK(bind(&r,4,&left)==PC_OK&&r.interp[4].verified==PC_ASSOC&&r.interp[4].refuted==(PC_IDENTITY|PC_COMM));
    CHECK(relate(&r,0,4,id,prov)==B_REFUTED);
    /* Exhaustive independent two-element oracle: all 16 tables x 16 tables x two permutations. */
    unsigned accepted=0, rejected=0;
    for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned flip=0;flip<2;flip++){
        b_registry q={0};pc_form f=form(1,1),g=form(2,2);b_input x=binary(a),y=binary(b);
        CHECK(admit(&q.forms,&f,&s)==PC_OK&&admit(&q.forms,&g,&s)==PC_OK&&bind(&q,0,&x)==PC_OK&&bind(&q,1,&y)==PC_OK);
        unsigned transformed=0;for(unsigned k=0;k<4;k++){unsigned dest=(((k>>1)^flip)<<1)|((k&1)^flip);transformed|=(((a>>k)&1)^flip)<<dest;}
        uint8_t m[B_N]={(uint8_t)flip,(uint8_t)(1^flip)};before=q;int rc=relate(&q,0,1,m,prov);
        if(transformed==b){CHECK(rc==PC_OK&&q.count==1);accepted++;}else{CHECK(rc==B_REFUTED&&!memcmp(&q,&before,sizeof q));rejected++;}
    }
    CHECK(accepted==32&&rejected==480);
    c=cyclic(4);for(unsigned i=5;i<PC_CAP;i++)CHECK(bind(&r,i,&c)==PC_OK);
    for(unsigned a=5;a<PC_CAP&&r.count<B_REL;a++)for(unsigned b=a+1;b<PC_CAP&&r.count<B_REL;b++)CHECK(relate(&r,a,b,id,prov)==PC_OK);
    CHECK(r.count==B_REL);before=r;CHECK(relate(&r,0,3,id,prov)==PC_LIMIT&&!memcmp(&r,&before,sizeof r));
    CHECK(relate(&r,0,1,perm,prov)==PC_OK&&!memcmp(&r,&before,sizeof r));
    /* retain parent application semantics and non-closed signature refusal */
    uint32_t arg[2]={1,1},out=99;CHECK(check_application(&r.forms,0,arg,2,&out)==PC_OK&&out==1);
    b_registry q={0};pc_form unary={.ns=1,.symbol=1,.arity=1,.args={1},.result=2};CHECK(admit(&q.forms,&unary,&s)==PC_OK);CHECK(bind(&q,s,&c)==B_UNSUPPORTED);
    printf("PC_R0B_SELFTEST=PASS CHECKS=%u REGISTRY_BYTES=%zu FORMS=%u RELATIONS=%u MAX_CARRIER=%u\n",checks,sizeof r,PC_CAP,B_REL,B_N);
    printf("EXHAUSTIVE_ISOMORPHISM_CASES=512 ACCEPTED=%u REJECTED=%u\n",accepted,rejected);
    puts("EQUIVALENCE=FINITE_INTERPRETATION_ISOMORPHISM_ONLY PROVENANCE=SYNTHETIC_UNAUTHENTICATED AUTHORITY=NONE TRANSITIVE_CLOSURE=NOT_IMPLEMENTED");return 0;
}
