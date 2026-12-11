/* SPDX-License-Identifier: Apache-2.0 */
/* DEV: category of admitted finite binary-operation interpretations. */
#include "pc_r0b_test_include.c"
#undef CHECK

enum { M_CAP=256, M_INJECTIVE=1, M_SURJECTIVE=2, M_UNITAL=4 };
typedef struct { uint32_t src,dst; uint8_t map[B_N]; } m_arrow;
typedef struct { m_arrow arrow; uint8_t provenance[32]; } m_record;
typedef struct { b_registry objects; m_record edges[M_CAP]; uint32_t count; } m_space;
static int object(const b_registry *r,uint32_t s){
    if(!r||r->forms.count>PC_CAP)return PC_INVALID;
    if(s>=r->forms.count)return PC_MISSING;
    if(!r->interp[s].present)return B_UNSUPPORTED;
    return valid(&r->interp[s].value)?PC_OK:PC_INVALID;
}
static int unit(const b_input *v){
    for(unsigned a=0;a<v->n;a++){int yes=1;for(unsigned b=0;b<v->n;b++)if(op(v,a,b)!=b||op(v,b,a)!=b)yes=0;if(yes)return (int)a;}return -1;
}
/* Exact endpoint slots are types; no implicit coercion through isomorphism.
 * Validate the entire total function, including zero tail. Failure is atomic. */
static int m_verify(const b_registry *r,const m_arrow *f,uint8_t *flags){
    if(!f||!flags)return PC_INVALID;
    int rc=object(r,f->src);if(rc)return rc;rc=object(r,f->dst);if(rc)return rc;
    const b_input *a=&r->interp[f->src].value,*b=&r->interp[f->dst].value;
    unsigned seen=0;uint8_t result=M_INJECTIVE;
    for(unsigned i=0;i<B_N;i++){
        if(i>=a->n){if(f->map[i])return PC_INVALID;continue;}
        unsigned j=f->map[i];if(j>=b->n)return PC_INVALID;
        if(seen&(1u<<j))result&=(uint8_t)~M_INJECTIVE;
        seen|=1u<<j;
    }
    for(unsigned i=0;i<a->n;i++)for(unsigned j=0;j<a->n;j++)if(f->map[op(a,i,j)]!=op(b,f->map[i],f->map[j]))return B_REFUTED;
    if(seen==(1u<<b->n)-1u)result|=M_SURJECTIVE;
    int u=unit(a),v=unit(b);if(u>=0&&v>=0&&f->map[u]==v)result|=M_UNITAL;
    *flags=result;return PC_OK;
}
static int m_equal(const m_arrow *a,const m_arrow *b){return a->src==b->src&&a->dst==b->dst&&!memcmp(a->map,b->map,B_N);}
static int m_identity(const b_registry *r,uint32_t s,m_arrow *out){
    if(!out)return PC_INVALID;
    int rc=object(r,s);if(rc)return rc;
    m_arrow a={.src=s,.dst=s};for(unsigned i=0;i<r->interp[s].value.n;i++)a.map[i]=(uint8_t)i;
    *out=a;return PC_OK;
}
/* g after f. Revalidate input and output; no graph writes or authority. */
static int m_compose(const b_registry *r,const m_arrow *f,const m_arrow *g,m_arrow *out){
    if(!f||!g||!out||f->dst!=g->src)return PC_INVALID;
    uint8_t flags;int rc=m_verify(r,f,&flags);if(rc)return rc;rc=m_verify(r,g,&flags);if(rc)return rc;
    m_arrow a={.src=f->src,.dst=g->dst};for(unsigned i=0;i<r->interp[f->src].value.n;i++)a.map[i]=g->map[f->map[i]];
    rc=m_verify(r,&a,&flags);if(rc)return rc;*out=a;return PC_OK;
}
static int m_admit(m_space *s,const m_arrow *a,const uint8_t prov[32],uint32_t *id){
    if(!s||!a||!prov||!id||s->count>M_CAP||!nonzero(prov,32))return PC_INVALID;
    uint8_t flags;int rc=m_verify(&s->objects,a,&flags);if(rc)return rc;
    for(uint32_t i=0;i<s->count;i++)if(m_equal(a,&s->edges[i].arrow)){*id=i;return PC_OK;}
    if(s->count==M_CAP)return PC_LIMIT;
    m_record x={.arrow=*a};memcpy(x.provenance,prov,32);s->edges[s->count]=x;*id=s->count++;return PC_OK;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}checks++;}while(0)
static int add_object(b_registry *r,unsigned id,b_input v){pc_form f=form(id,id);uint32_t s;int rc=admit(&r->forms,&f,&s);return rc?rc:bind(r,s,&v);}
/* Independent bit-table oracle: all 16 two-element magmas, all 4 functions. */
static int oracle(unsigned a,unsigned b,unsigned f){
    for(unsigned k=0;k<4;k++){
        unsigned x=(f>>(k>>1))&1u,y=(f>>(k&1u))&1u;
        if(((f>>((a>>k)&1u))&1u)!=((b>>(2*x+y))&1u))return 0;
    }return 1;
}
static unsigned compose_bits(unsigned f,unsigned g){return ((g>>(f&1u))&1u)|(((g>>((f>>1)&1u))&1u)<<1);}
static m_arrow arrow(unsigned a,unsigned b,unsigned f){m_arrow x={.src=a,.dst=b,.map={(uint8_t)(f&1u),(uint8_t)((f>>1)&1u)}};return x;}
static int pc_r1_parent_selftest(void){
    if(pc_r0b_parent_selftest())return 1;
    unsigned checks=0,accepted=0,rejected=0,chains=0,assoc=0; m_space s={0},before={0};
    for(unsigned i=0;i<16;i++)CHECK(add_object(&s.objects,i+1,binary(i))==PC_OK);
    uint8_t ok[16][16][4]={0};
    for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned f=0;f<4;f++){
        m_arrow x=arrow(a,b,f);uint8_t flags=0xff;int rc=m_verify(&s.objects,&x,&flags);int expect=oracle(a,b,f);ok[a][b][f]=(uint8_t)expect;
        if(expect){CHECK(rc==PC_OK);CHECK(!!(flags&M_INJECTIVE)==(f==1||f==2)&&!!(flags&M_SURJECTIVE)==(f==1||f==2));accepted++;}
        else{CHECK(rc==B_REFUTED&&flags==0xff);rejected++;}
    }
    for(unsigned a=0;a<16;a++)for(unsigned b=0;b<16;b++)for(unsigned f=0;f<4;f++)if(ok[a][b][f]){
        m_arrow x=arrow(a,b,f),i,j,y;CHECK(m_identity(&s.objects,a,&i)==PC_OK&&m_identity(&s.objects,b,&j)==PC_OK);
        CHECK(m_compose(&s.objects,&i,&x,&y)==PC_OK&&m_equal(&x,&y));CHECK(m_compose(&s.objects,&x,&j,&y)==PC_OK&&m_equal(&x,&y));
        for(unsigned c=0;c<16;c++)for(unsigned g=0;g<4;g++)if(ok[b][c][g]){
            m_arrow z=arrow(b,c,g),want=arrow(a,c,compose_bits(f,g)),fg;
            CHECK(m_compose(&s.objects,&x,&z,&fg)==PC_OK&&m_equal(&fg,&want)&&oracle(a,c,compose_bits(f,g)));chains++;
            for(unsigned d=0;d<16;d++)for(unsigned h=0;h<4;h++)if(ok[c][d][h]){
                m_arrow q=arrow(c,d,h),gh,l,r;CHECK(m_compose(&s.objects,&fg,&q,&l)==PC_OK&&m_compose(&s.objects,&z,&q,&gh)==PC_OK&&m_compose(&s.objects,&x,&gh,&r)==PC_OK&&m_equal(&l,&r));assoc++;
            }
        }
    }
    /* Unequal cardinalities: Z4 -> Z2 quotient, Z2 -> Z4 inclusion. */
    CHECK(add_object(&s.objects,17,cyclic(4))==PC_OK&&add_object(&s.objects,18,cyclic(2))==PC_OK);
    m_arrow quotient={.src=16,.dst=17,.map={0,1,0,1}},incl={.src=17,.dst=16,.map={0,2}},out={0},sentinel={.src=99,.dst=99,.map={9}};
    uint8_t flags=0;CHECK(m_verify(&s.objects,&quotient,&flags)==PC_OK&&flags==(M_SURJECTIVE|M_UNITAL));CHECK(m_verify(&s.objects,&incl,&flags)==PC_OK&&flags==(M_INJECTIVE|M_UNITAL));
    CHECK(m_compose(&s.objects,&quotient,&incl,&out)==PC_OK&&out.src==16&&out.dst==16&&out.map[1]==2);
    out=sentinel;CHECK(m_compose(&s.objects,&quotient,&quotient,&out)==PC_INVALID&&m_equal(&out,&sentinel));
    m_arrow bad=quotient;bad.map[4]=1;flags=99;CHECK(m_verify(&s.objects,&bad,&flags)==PC_INVALID&&flags==99);bad=quotient;bad.map[0]=2;CHECK(m_verify(&s.objects,&bad,&flags)==PC_INVALID&&flags==99);
    bad=quotient;bad.map[1]=0;CHECK(m_compose(&s.objects,&bad,&incl,&out)==B_REFUTED&&m_equal(&out,&sentinel));
    /* Monoid unit preservation is classified, not required for magma arrows. */
    b_input meet={.n=2,.table={0,0,0,1},.provenance={1}};CHECK(add_object(&s.objects,19,meet)==PC_OK);m_arrow const0=arrow(18,18,0);CHECK(m_verify(&s.objects,&const0,&flags)==PC_OK&&!(flags&M_UNITAL));
    uint8_t prov[32]={3},other[32]={4},zero[32]={0};uint32_t id=999;before=s;CHECK(m_admit(&s,&quotient,zero,&id)==PC_INVALID&&id==999&&!memcmp(&s,&before,sizeof s));
    CHECK(m_admit(&s,&quotient,prov,&id)==PC_OK&&id==0);before=s;CHECK(m_admit(&s,&quotient,other,&id)==PC_OK&&id==0&&!memcmp(&s,&before,sizeof s));
    for(unsigned a=0;a<16&&s.count<M_CAP;a++)for(unsigned b=0;b<16&&s.count<M_CAP;b++)for(unsigned f=0;f<4&&s.count<M_CAP;f++)if(ok[a][b][f]){m_arrow x=arrow(a,b,f);CHECK(m_admit(&s,&x,prov,&id)==PC_OK);}
    CHECK(s.count==M_CAP);before=s;id=999;CHECK(m_admit(&s,&incl,prov,&id)==PC_LIMIT&&id==999&&!memcmp(&s,&before,sizeof s));CHECK(m_admit(&s,&quotient,prov,&id)==PC_OK&&id==0&&!memcmp(&s,&before,sizeof s));
    printf("PC_R1_SELFTEST=PASS CHECKS=%u SPACE_BYTES=%zu EDGE_CAP=%u\n",checks,sizeof s,M_CAP);
    printf("EXHAUSTIVE_HOM_CASES=%u ACCEPTED=%u REJECTED=%u COMPOSABLE_PAIRS=%u ASSOCIATIVE_TRIPLES=%u\n",accepted+rejected,accepted,rejected,chains,assoc);
    puts("CATEGORY=FINITE_MAGMAS UNIT_PRESERVATION=CLASSIFIED NOT_REQUIRED COMPOSITION=PURE_EXPLICIT NO_IMPLICIT_COERCION AUTHORITY=NONE");return 0;
}
