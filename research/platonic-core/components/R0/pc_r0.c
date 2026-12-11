/* SPDX-License-Identifier: Apache-2.0
 * Standalone DEV prototype. No runtime, persistence or authority integration. */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

enum { PC_CAP=64, PC_ARITY=4, PC_WIRE=40, PC_OK=0, PC_INVALID=1, PC_CONFLICT=2, PC_LIMIT=3, PC_MISSING=4 };
/* Sorts and nominal keys are trusted, synthetic, nonzero identifiers.
 * Law bits are declared claims only; they are NOT proofs or authorization. */
enum { PC_ASSOC=1, PC_IDENTITY=2, PC_COMM=4, PC_LAWS=7 };
typedef struct { uint32_t ns, symbol, arity, args[PC_ARITY], result, laws; } pc_form;
typedef struct { uint8_t bytes[PC_WIRE]; } pc_key;
typedef struct { pc_key keys[PC_CAP]; uint32_t count; } pc_registry;
static void put32(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
static uint32_t get32(const uint8_t *p){uint32_t x=0;for(unsigned i=0;i<4;i++)x|=(uint32_t)p[i]<<(8*i);return x;}
static int encode(const pc_form *f,pc_key *out){
    if(!f||!out||!f->ns||!f->symbol||!f->result||f->arity>PC_ARITY||(f->laws&~(uint32_t)PC_LAWS))return PC_INVALID;
    for(unsigned i=0;i<PC_ARITY;i++)if((i<f->arity)!=(f->args[i]!=0))return PC_INVALID;
    /* Declared binary closed-operation laws require T x T -> T. */
    if(f->laws&&(f->arity!=2||f->args[0]!=f->result||f->args[1]!=f->result))return PC_INVALID;
    pc_key k={{'P','C','0',1}}; put32(k.bytes+4,f->ns);put32(k.bytes+8,f->symbol);put32(k.bytes+12,f->arity);
    for(unsigned i=0;i<PC_ARITY;i++)put32(k.bytes+16+4*i,f->args[i]);
    put32(k.bytes+32,f->result);put32(k.bytes+36,f->laws);*out=k;return PC_OK;
}
static int identical(const pc_key *a,const pc_key *b){return memcmp(a->bytes,b->bytes,PC_WIRE)==0;}
static int admit(pc_registry *r,const pc_form *f,uint32_t *slot){
    pc_key k;if(!r||!slot||r->count>PC_CAP||encode(f,&k))return PC_INVALID;
    for(uint32_t i=0;i<r->count;i++){
        if(identical(&k,&r->keys[i])){*slot=i;return PC_OK;}
        if(!memcmp(k.bytes+4,r->keys[i].bytes+4,8))return PC_CONFLICT;
    }
    if(r->count==PC_CAP)return PC_LIMIT;
    r->keys[r->count]=k;*slot=r->count++;return PC_OK;
}
/* The registry is nominal; identical types/laws never establish equivalence.
 * Cross-domain isomorphisms and proof-carrying relations belong to later phases. */
static int check_application(const pc_registry *r,uint32_t slot,const uint32_t *args,uint32_t arity,uint32_t *result){
    if(!r||!result||arity>PC_ARITY||(arity&&!args)||r->count>PC_CAP)return PC_INVALID;
    if(slot>=r->count)return PC_MISSING;
    const uint8_t *p=r->keys[slot].bytes;
    if(arity!=get32(p+12))return PC_INVALID;
    for(uint32_t i=0;i<arity;i++)if(args[i]!=get32(p+16+4*i))return PC_INVALID;
    *result=get32(p+32);return PC_OK;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);return 1;}checks++;}while(0)
int main(void){
    unsigned checks=0;pc_registry r={0};uint32_t a=99,b=99,s=99,out=99;
    pc_form f={.ns=1,.symbol=1,.arity=2,.args={7,7},.result=7,.laws=PC_ASSOC|PC_IDENTITY};
    pc_form g=f;g.symbol=2;pc_key k={{0}},l={{0}};
    CHECK(encode(&f,&k)==PC_OK);CHECK(k.bytes[0]=='P'&&k.bytes[3]==1&&get32(k.bytes+32)==7);
    CHECK(encode(&f,&l)==PC_OK&&identical(&k,&l));CHECK(encode(&g,&l)==PC_OK&&!identical(&k,&l));
    CHECK(admit(&r,&f,&a)==PC_OK&&a==0&&r.count==1);CHECK(admit(&r,&f,&s)==PC_OK&&s==a&&r.count==1);
    CHECK(admit(&r,&g,&b)==PC_OK&&b==1&&r.count==2);
    pc_registry snapshot=r;g.laws|=PC_COMM;s=99;
    CHECK(admit(&r,&g,&s)==PC_CONFLICT&&s==99&&!memcmp(&r,&snapshot,sizeof r));
    g=f;g.args[1]=8;CHECK(admit(&r,&g,&s)==PC_INVALID&&s==99&&!memcmp(&r,&snapshot,sizeof r));
    g=f;g.args[3]=9;CHECK(encode(&g,&k)==PC_INVALID);g=f;g.laws=8;CHECK(encode(&g,&k)==PC_INVALID);
    g=f;g.arity=5;CHECK(encode(&g,&k)==PC_INVALID);g=f;g.ns=0;CHECK(encode(&g,&k)==PC_INVALID);
    uint32_t args[]={7,7};CHECK(check_application(&r,a,args,2,&out)==PC_OK&&out==7);
    args[1]=8;out=99;CHECK(check_application(&r,a,args,2,&out)==PC_INVALID&&out==99);
    CHECK(check_application(&r,a,NULL,2,&out)==PC_INVALID&&out==99);
    CHECK(check_application(&r,63,args,2,&out)==PC_MISSING&&out==99);
    CHECK(check_application(&r,a,args,1,&out)==PC_INVALID&&out==99);
    for(uint32_t i=3;i<=PC_CAP;i++){g=f;g.symbol=i;CHECK(admit(&r,&g,&s)==PC_OK&&s==i-1);}
    snapshot=r;g.symbol=PC_CAP+1;s=99;CHECK(admit(&r,&g,&s)==PC_LIMIT&&s==99&&!memcmp(&r,&snapshot,sizeof r));
    CHECK(admit(&r,&f,&s)==PC_OK&&s==0&&r.count==PC_CAP);
    printf("PC_R0_SELFTEST=PASS CHECKS=%u CAPACITY=%u KEY_BYTES=%u REGISTRY_BYTES=%zu\n",checks,PC_CAP,PC_WIRE,sizeof r);
    puts("EQUIVALENCE=EXACT_CANONICAL_IDENTITY_ONLY LAW_VERIFICATION=NOT_IMPLEMENTED AUTHORITY=NONE");return 0;
}
