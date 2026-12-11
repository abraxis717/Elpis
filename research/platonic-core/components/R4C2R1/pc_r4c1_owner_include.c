/* SPDX-License-Identifier: Apache-2.0 */
/* DEV serialized owner fixture. No RuntimeCore/ECS_C/model-wire integration. */
#include "pc_r4b_owner_include.c"
#undef CHECK
#include <stdlib.h>
#include <stdatomic.h>
enum { O_CAP=16,O_ATTEMPTS=0,O_PROPOSALS=1,O_SCAN=2,O_PROJECT=3,O_N=4 };
enum { O_STATE=40,O_TOKEN=41,O_FUEL=42,O_FULL=43,O_STALE=44,O_BUSY=45,O_EXHAUSTED=46 };
enum { O_PENDING=1,O_APPROVED=2,O_REJECTED=3 };
typedef struct { uint64_t v[O_N]; } o_budget;
static const o_budget o_ceiling={{4096,1024,4096u*P_CAP,4096u*B_N}};
typedef struct { uint64_t ticket; uint8_t state,request[S_REQ],digest[32]; } o_entry;
typedef struct { uint8_t frame[S_RES]; uint64_t ticket; } o_reply;
typedef struct { uint64_t identity,epoch,turn; const gd_index *geometry; unsigned live; o_budget limit,used; t_view view; o_entry queue[O_CAP]; } o_owner;
/* Process-local lifetime identities only, not credentials. A single serialized
 * owner is the trust boundary; counters protect against accidental stale reuse. */
static _Atomic uint64_t o_counter;
static uint64_t o_next(void){uint64_t x=atomic_load_explicit(&o_counter,memory_order_relaxed);do{if(x==UINT64_MAX)return 0;}while(!atomic_compare_exchange_weak_explicit(&o_counter,&x,x+1,memory_order_relaxed,memory_order_relaxed));return x+1;}
static void o_le64(uint8_t p[8],uint64_t n){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(n>>(8*i));}
static void o_scope(uint64_t owner,uint64_t epoch,const uint8_t scope[32],uint8_t out[32]){
    uint8_t b[48];memcpy(b,scope,32);o_le64(b+32,owner);o_le64(b+40,epoch);s_hash("elpis.platonic.owner.scope.v1",b,sizeof b,out);
}
static int o_create(const gd_index *g,o_owner **out){
    if(!g||!out)return PC_INVALID;
    o_owner *o=calloc(1,sizeof *o);if(!o)return PC_LIMIT;
    o->identity=o_next();if(!o->identity){free(o);return O_EXHAUSTED;}
    o->geometry=g;*out=o;return PC_OK;
}
static void o_destroy(o_owner *o){free(o);}
/* Owner-only construction; immutable copied view. Failed rotation preserves
 * all current state. Successful rotation retires every old queue occurrence. */
static int o_replace(o_owner *o,const p_core *c,const r_registry *p,p_policy policy,const uint8_t scope[32]){
    if(!o||!scope||!nonzero(scope,32))return PC_INVALID;
    if(o->turn)return O_BUSY;
    if(o->epoch==UINT64_MAX)return O_EXHAUSTED;
    uint8_t bound[32];o_scope(o->identity,o->epoch+1,scope,bound);t_view v={0};
    int rc=t_open(c,o->geometry,p,policy,bound,&v);if(rc)return rc;
    o->view=v;o->epoch++;o->live=1;memset(o->queue,0,sizeof o->queue);return PC_OK;
}
static int o_retire(o_owner *o){
    if(!o||!o->live)return O_STATE;
    if(o->turn)return O_BUSY;
    o->live=0;memset(&o->view,0,sizeof o->view);memset(o->queue,0,sizeof o->queue);return PC_OK;
}
static int o_begin(o_owner *o,const o_budget *b,uint64_t *out){
    if(!o||!b||!out)return PC_INVALID;
    if(!o->live)return O_STATE;
    if(o->turn)return O_BUSY;
    for(unsigned i=0;i<O_N;i++)if(b->v[i]>o_ceiling.v[i])return O_FUEL;
    uint64_t t=o_next();if(!t)return O_EXHAUSTED;
    o->limit=*b;memset(&o->used,0,sizeof o->used);o->turn=t;*out=t;return PC_OK;
}
static int o_end(o_owner *o,uint64_t t){if(!o||!t||t!=o->turn)return O_TOKEN;o->turn=0;return PC_OK;}
static int o_charge(o_owner *o,o_budget b){
    for(unsigned i=0;i<O_N;i++)if(b.v[i]>o->limit.v[i]-o->used.v[i])return O_FUEL;
    for(unsigned i=0;i<O_N;i++)o->used.v[i]+=b.v[i];
    return PC_OK;
}
/* Serialized model entry: valid turn first, then charge EVERY request attempt,
 * including malformed and stale frames. Heavy op reservation is all-or-none
 * and additional to attempt charge. No refund on semantic/queue refusal.
 * Proposal units include one full verifier + <=16 entry scan; FIND reserves
 * all 128 slots, PROJECT reserves eight pairs. Not measured CPU/FLOPs. */
static int o_call(o_owner *o,uint64_t t,const uint8_t *q,size_t n,o_reply *out){
    if(!o||!t||o->turn!=t)return O_TOKEN;
    int rc=o_charge(o,(o_budget){{1,0,0,0}});if(rc)return rc;
    if(!q||!out||n!=S_REQ)return S_FRAME;
    int proposal=!memcmp(q,"PCQ1",4)&&q[4]==S_PROPOSE;
    int retrieval=!memcmp(q,"PCQ2",4);o_budget b={{0,0,0,0}};
    if(proposal)b.v[O_PROPOSALS]=1;
    if(retrieval&&q[4]==T_FIND)b.v[O_SCAN]=P_CAP;
    if(retrieval&&q[4]==T_PROJECT)b.v[O_PROJECT]=B_N;
    rc=o_charge(o,b);if(rc)return rc;
    o_reply r={0};
    if(retrieval)rc=t_dispatch(&o->view,o->geometry,q,n,r.frame,sizeof r.frame);
    else rc=s_dispatch(&o->view.forms,q,n,r.frame,sizeof r.frame);
    if(rc)return rc;
    if(proposal&&!r.frame[5]){
        unsigned slot=O_CAP;
        for(unsigned i=0;i<O_CAP;i++){
            const o_entry *e=&o->queue[i];
            if(!e->ticket){if(slot==O_CAP)slot=i;continue;}
            /* Exact canonical bytes as well as digest; no digest-only alias. */
            if(!memcmp(e->request,q,S_REQ)&&!memcmp(e->digest,r.frame+64,32)){r.ticket=e->ticket;*out=r;return PC_OK;}
        }
        if(slot==O_CAP)return O_FULL;
        uint64_t ticket=o_next();if(!ticket)return O_EXHAUSTED;
        o_entry e={0};e.ticket=ticket;e.state=O_PENDING;memcpy(e.request,q,S_REQ);memcpy(e.digest,r.frame+64,32);o->queue[slot]=e;r.ticket=ticket;
    }
    *out=r;return PC_OK;
}
/* Operator-only, no model opcode. Review is an inert decision, not a witness
 * admission, ECS_C authorization, or mutation token. Outputs are copies. */
static int o_peek(const o_owner *o,unsigned slot,o_entry *out){if(!o||!out||slot>=O_CAP)return PC_INVALID;if(!o->live)return O_STATE;if(!o->queue[slot].ticket)return PC_MISSING;*out=o->queue[slot];return PC_OK;}
static o_entry *o_find(o_owner *o,uint64_t ticket,const uint8_t digest[32]){
    if(!ticket||!digest)return NULL;
    for(unsigned i=0;i<O_CAP;i++)if(o->queue[i].ticket==ticket&&!memcmp(o->queue[i].digest,digest,32))return &o->queue[i];
    return NULL;
}
static int o_review(o_owner *o,uint64_t ticket,const uint8_t digest[32],unsigned decision){
    if(!o||!o->live)return O_STATE;
    if(o->turn)return O_BUSY;
    if(decision!=O_APPROVED&&decision!=O_REJECTED)return PC_INVALID;
    o_entry *e=o_find(o,ticket,digest);if(!e)return O_STALE;
    if(e->state!=O_PENDING)return O_STATE;
    uint8_t r[S_RES];int rc=s_dispatch(&o->view.forms,e->request,S_REQ,r,S_RES);
    if(rc||r[4]!=S_PROPOSE||r[5]||memcmp(e->digest,r+64,32))return O_STALE;
    e->state=(uint8_t)decision;return PC_OK;
}
static int o_reap(o_owner *o,uint64_t ticket,const uint8_t digest[32]){
    if(!o||!o->live)return O_STATE;
    if(o->turn)return O_BUSY;
    o_entry *e=o_find(o,ticket,digest);if(!e)return O_STALE;
    if(e->state!=O_APPROVED&&e->state!=O_REJECTED)return O_STATE;
    memset(e,0,sizeof *e);return PC_OK;
}
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line=%d expr=%s\n",__LINE__,#x);goto done;}checks++;}while(0)
static int pc_r4c1_parent_selftest(void){
    if(pc_r4b_parent_selftest())return 1;
    unsigned checks=0,fuzz=0,accepted=0,reviewed=0;int result=1;gd_index *g=NULL;o_owner *o=NULL,*other=NULL;
    p_core c={0},before;r_registry p={0},pb;uint8_t scope[32]={9},prov[32]={3},map[8]={0,1,0,1},q[S_REQ],saved[S_REQ],oldq[S_REQ],base[S_REQ],raw[S_RES];
    o_reply r,sent,first;memset(&sent,0xa5,sizeof sent);o_entry entry,es;memset(&es,0xa5,sizeof es);
    uint64_t t=0,u=0,e=0;uint32_t edge,w,a,b;uint8_t d[32];p_policy policy={7,4};
    CHECK(gd_create(&g)==GD_OK);CHECK(o_create(g,&o)==PC_OK&&o_create(g,&other)==PC_OK&&o->identity!=other->identity);
    CHECK(o_begin(o,&o_ceiling,&t)==O_STATE&&t==0);
    CHECK(add_object(&c.space.objects,1,cyclic(4))==PC_OK);
    for(unsigned i=2;i<=20;i++)CHECK(add_object(&c.space.objects,i,cyclic(2))==PC_OK);
    m_arrow f={.src=0,.dst=1,.map={0,1,0,1}};CHECK(m_admit(&c.space,&f,prov,&edge)==PC_OK&&p_direct(&c,edge,policy,&w)==PC_OK);
    uint32_t av[4]={0,1,2,3},bv[2]={4,5},ac[B_N],bc[B_N];CHECK(r_codes(g,av,4,ac)&&r_codes(g,bv,2,bc));CHECK(r_admit(&c,g,&p,0,ac,&a)==PC_OK&&r_admit(&c,g,&p,1,bc,&b)==PC_OK);
    before=c;pb=p;CHECK(o_replace(o,&c,&p,policy,scope)==PC_OK&&o_replace(other,&c,&p,policy,scope)==PC_OK);
    CHECK(memcmp(o->view.digest,other->view.digest,32)&&memcmp(o->view.forms.digest,other->view.forms.digest,32));
    printf("R4C1_VECTOR OWNER=%llu EPOCH=%llu TRUSTED=",(unsigned long long)o->identity,(unsigned long long)o->epoch);s_hex(scope,32);printf(" SCOPED=");s_hex(o->view.forms.scope,32);puts("");
    o_budget bad=o_ceiling;bad.v[0]++;CHECK(o_begin(o,&bad,&t)==O_FUEL&&t==0);
    CHECK(o_begin(o,&o_ceiling,&t)==PC_OK&&o_begin(other,&o_ceiling,&u)==PC_OK&&t!=u);
    e=777;CHECK(o_begin(o,&o_ceiling,&e)==O_BUSY&&e==777);CHECK(o_replace(o,&c,&p,policy,scope)==O_BUSY&&o_retire(o)==O_BUSY);
    s_request(q,S_HELLO,&o->view.forms,0,0,NULL);r=sent;CHECK(o_call(o,u,q,S_REQ,&r)==O_TOKEN&&!memcmp(&r,&sent,sizeof r)&&!o->used.v[0]);
    CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!r.ticket&&s_dispatch(&o->view.forms,q,S_REQ,raw,S_RES)==PC_OK&&!memcmp(r.frame,raw,S_RES));
    t_request(q,T_HELLO,&o->view,0,0,0);CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!r.ticket&&t_dispatch(&o->view,g,q,S_REQ,raw,S_RES)==PC_OK&&!memcmp(r.frame,raw,S_RES));
    t_request(q,T_FIND,&o->view,0,1,0);CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!r.frame[5]&&get32(r.frame+40)==w&&o->used.v[O_SCAN]==P_CAP);
    t_request(q,T_PROJECT,&o->view,a,b,w);CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!r.frame[5]&&t_dispatch(&o->view,g,q,S_REQ,raw,S_RES)==PC_OK&&!memcmp(r.frame,raw,S_RES)&&o->used.v[O_PROJECT]==B_N);
    s_request(q,S_PROPOSE,&o->view.forms,0,1,map);memcpy(saved,q,S_REQ);memcpy(oldq,q,S_REQ);
    r=sent;CHECK(o_call(other,u,q,S_REQ,&r)==S_STALE&&!memcmp(&r,&sent,sizeof r)&&other->used.v[0]==1&&other->used.v[1]==1);
    CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!r.frame[5]&&r.ticket);accepted++;first=r;
    CHECK(o_call(o,t,q,S_REQ,&r)==PC_OK&&!memcmp(&r,&first,sizeof r));
    CHECK(o_peek(o,0,&entry)==PC_OK&&entry.ticket==first.ticket&&entry.state==O_PENDING&&!memcmp(entry.request,saved,S_REQ));memcpy(d,entry.digest,32);
    CHECK(o_review(o,entry.ticket,d,O_APPROVED)==O_BUSY&&o_reap(o,entry.ticket,d)==O_BUSY);
    CHECK(o_end(o,t)==PC_OK&&o_end(other,u)==PC_OK&&o_end(o,t)==O_TOKEN);
    CHECK(o_review(other,entry.ticket,d,O_APPROVED)==O_STALE);CHECK(o_reap(o,entry.ticket,d)==O_STATE);
    d[0]^=1;CHECK(o_review(o,entry.ticket,d,O_APPROVED)==O_STALE);d[0]^=1;
    CHECK(o_review(o,entry.ticket,d,0)==PC_INVALID&&o_review(o,entry.ticket,d,O_APPROVED)==PC_OK);reviewed++;
    CHECK(o_review(o,entry.ticket,d,O_REJECTED)==O_STATE&&o_peek(o,0,&entry)==PC_OK&&entry.state==O_APPROVED);
    CHECK(o_begin(o,&o_ceiling,&u)==PC_OK&&u!=t);r=sent;CHECK(o_call(o,t,saved,S_REQ,&r)==O_TOKEN&&!memcmp(&r,&sent,sizeof r));
    CHECK(o_call(o,u,saved,S_REQ,&r)==PC_OK&&r.ticket==first.ticket); /* reviewed replay still deduped */
    for(unsigned i=2;i<=O_CAP;i++){s_request(q,S_PROPOSE,&o->view.forms,0,i,map);CHECK(o_call(o,u,q,S_REQ,&r)==PC_OK&&!r.frame[5]&&r.ticket!=first.ticket);accepted++;}
    o_entry full[O_CAP];memcpy(full,o->queue,sizeof full);o_budget charged=o->used;
    s_request(q,S_PROPOSE,&o->view.forms,0,O_CAP+1,map);r=sent;CHECK(o_call(o,u,q,S_REQ,&r)==O_FULL&&!memcmp(&r,&sent,sizeof r));
    CHECK(!memcmp(full,o->queue,sizeof full)&&o->used.v[0]==charged.v[0]+1&&o->used.v[1]==charged.v[1]+1);
    CHECK(o_call(o,u,saved,S_REQ,&r)==PC_OK&&r.ticket==first.ticket); /* duplicate even when full */
    uint8_t invalid[8]={0,1,1,1};s_request(q,S_PROPOSE,&o->view.forms,0,1,invalid);CHECK(o_call(o,u,q,S_REQ,&r)==PC_OK&&r.frame[5]==B_REFUTED&&!r.ticket&&!memcmp(full,o->queue,sizeof full));
    CHECK(o_end(o,u)==PC_OK);CHECK(o_reap(o,first.ticket,d)==PC_OK&&o_review(o,first.ticket,d,O_APPROVED)==O_STALE);
    entry=es;CHECK(o_peek(o,0,&entry)==PC_MISSING&&!memcmp(&entry,&es,sizeof entry));
    CHECK(o_begin(o,&o_ceiling,&u)==PC_OK);CHECK(o_call(o,u,saved,S_REQ,&r)==PC_OK&&r.ticket!=first.ticket);accepted++;uint64_t replacement=r.ticket;CHECK(o_end(o,u)==PC_OK);
    CHECK(o_review(o,replacement,d,O_REJECTED)==PC_OK);reviewed++;CHECK(o_reap(o,replacement,d)==PC_OK);
    /* Every one-short dimension. A denied heavy reservation consumes only the attempt. */
    for(unsigned dim=0;dim<O_N;dim++){
        o_budget lim={{2,1,P_CAP,B_N}};lim.v[dim]=dim==0?0:lim.v[dim]-1;
        if(dim==O_SCAN)t_request(q,T_FIND,&o->view,0,1,0);else if(dim==O_PROJECT)t_request(q,T_PROJECT,&o->view,a,b,w);else memcpy(q,saved,S_REQ);
        CHECK(o_begin(o,&lim,&u)==PC_OK);r=sent;CHECK(o_call(o,u,q,S_REQ,&r)==O_FUEL&&!memcmp(&r,&sent,sizeof r));
        CHECK(o->used.v[0]==(dim?1u:0u)&&!o->used.v[1]&&!o->used.v[2]&&!o->used.v[3]);CHECK(o_end(o,u)==PC_OK);
    }
    o_budget lim={{3,1,P_CAP,B_N}};CHECK(o_begin(o,&lim,&u)==PC_OK);
    memcpy(q,saved,S_REQ);q[5]=1;r=sent;CHECK(o_call(o,u,q,S_REQ,&r)==S_FRAME&&!memcmp(&r,&sent,sizeof r)&&o->used.v[1]==1);
    CHECK(o_call(o,u,saved,S_REQ,&r)==O_FUEL&&o->used.v[0]==2&&o->used.v[1]==1);
    CHECK(o_call(o,u,NULL,0,&r)==S_FRAME&&o->used.v[0]==3);CHECK(o_call(o,u,saved,S_REQ,&r)==O_FUEL&&o->used.v[0]==3);CHECK(o_end(o,u)==PC_OK);
    /* Failed rotation does not retire valid queue entries; success invalidates
     * even content-identical snapshots, including both codec digests. */
    t_view view=o->view; o_entry queue[O_CAP];memcpy(queue,o->queue,sizeof queue);uint64_t epoch=o->epoch;
    c.witness[w].kind=0;CHECK(o_replace(o,&c,&p,policy,scope)==P_LINEAGE&&o->epoch==epoch&&!memcmp(&o->view,&view,sizeof view)&&!memcmp(o->queue,queue,sizeof queue));c=before;
    CHECK(o_replace(o,&c,&p,policy,scope)==PC_OK&&o->epoch==epoch+1&&memcmp(o->view.digest,view.digest,32)&&memcmp(o->view.forms.digest,view.forms.digest,32));
    CHECK(o_review(o,queue[1].ticket,queue[1].digest,O_APPROVED)==O_STALE);
    for(unsigned i=0;i<O_CAP;i++)CHECK(o_peek(o,i,&entry)==PC_MISSING);
    CHECK(o_begin(o,&o_ceiling,&u)==PC_OK);r=sent;CHECK(o_call(o,u,oldq,S_REQ,&r)==S_STALE&&!memcmp(&r,&sent,sizeof r));
    t_request(q,T_WITNESS,&view,w,0,0);CHECK(o_call(o,u,q,S_REQ,&r)==S_STALE&&!memcmp(&r,&sent,sizeof r));CHECK(o_end(o,u)==PC_OK);
    CHECK(o_retire(o)==PC_OK&&o_begin(o,&o_ceiling,&u)==O_STATE&&o_call(o,u,oldq,S_REQ,&r)==O_TOKEN);
    CHECK(o_replace(o,&c,&p,policy,scope)==PC_OK&&o->epoch==epoch+2);
    /* Mutation fuzz under bounded turns. Every request is charged, no proposal
     * can enter the queue unless the parent verifier actually accepts it. */
    t_request(base,T_PROJECT,&o->view,a,b,w);
    for(unsigned i=0;i<S_REQ;i++){
        CHECK(o_begin(o,&o_ceiling,&u)==PC_OK);
        for(unsigned x=0;x<256;x++)if(x!=base[i]){memcpy(q,base,S_REQ);q[i]=(uint8_t)x;r=sent;int rc=o_call(o,u,q,S_REQ,&r);CHECK(rc==PC_OK||rc==S_FRAME||rc==S_STALE);CHECK(rc==PC_OK?(!r.ticket&&!memcmp(r.frame,"PCR2",4)):!memcmp(&r,&sent,sizeof r));fuzz++;}
        CHECK(o->used.v[O_ATTEMPTS]==255&&o->used.v[O_PROJECT]<=255*B_N&&o->used.v[O_PROPOSALS]==0);CHECK(o_end(o,u)==PC_OK);
    }
    for(unsigned i=0;i<O_CAP;i++)CHECK(o_peek(o,i,&entry)==PC_MISSING);
    CHECK(!memcmp(&c,&before,sizeof c)&&!memcmp(&p,&pb,sizeof p));
    /* Independent exhaustive oracle for Z4 -> Z2: only zero and parity maps.
     * Compare the owner output with the pure codec for every possible map. */
    CHECK(o_begin(o,&o_ceiling,&u)==PC_OK);
    unsigned validmaps=0;
    for(unsigned m=0;m<16;m++){
        uint8_t z[8]={0};for(unsigned k=0;k<4;k++)z[k]=(uint8_t)((m>>k)&1u);
        s_request(q,S_PROPOSE,&o->view.forms,0,1,z);
        CHECK(o_call(o,u,q,S_REQ,&r)==PC_OK&&s_dispatch(&o->view.forms,q,S_REQ,raw,S_RES)==PC_OK&&!memcmp(r.frame,raw,S_RES));
        int ok=m==0||m==10;CHECK((r.frame[5]==PC_OK)==ok&&!!r.ticket==ok);
        if(ok){accepted++;validmaps++;}
    }
    CHECK(validmaps==2&&o->used.v[O_PROPOSALS]==16&&o->used.v[O_ATTEMPTS]==16);
    CHECK(o_end(o,u)==PC_OK);
    for(unsigned i=0;i<2;i++){CHECK(o_peek(o,i,&entry)==PC_OK&&entry.state==O_PENDING);CHECK(o_review(o,entry.ticket,entry.digest,i?O_REJECTED:O_APPROVED)==PC_OK);reviewed++;}
    CHECK(o_replace(o,&c,&p,(p_policy){7,7},scope)==PC_OK);
    CHECK(o_begin(o,&o_ceiling,&u)==PC_OK);s_request(q,S_PROPOSE,&o->view.forms,0,1,map);CHECK(o_call(o,u,q,S_REQ,&r)==PC_OK&&r.frame[5]==P_DENIED&&!r.ticket);
    for(unsigned i=0;i<O_CAP;i++)CHECK(o_peek(o,i,&entry)==PC_MISSING);
    CHECK(o_end(o,u)==PC_OK);
    /* Exhaustion of the lifetime namespace cannot wrap or publish new state. */
    atomic_store(&o_counter,UINT64_MAX);e=777;CHECK(o_begin(o,&o_ceiling,&e)==O_EXHAUSTED&&e==777&&!o->turn);
    printf("PC_R4C1_SELFTEST=PASS CHECKS=%u FUZZ=%u QUEUED=%u REVIEWED=%u QUEUE_CAP=%u OWNER_BYTES=%zu ENTRY_BYTES=%zu REPLY_BYTES=%zu\n",checks,fuzz,accepted,reviewed,O_CAP,sizeof *o,sizeof(o_entry),sizeof(o_reply));
    puts("SCOPE=ISOLATED_SERIALIZED_OWNER_FIXTURE REVIEW=INERT AUTHORITY=NONE MUTATION=QUEUE_ONLY RUNTIMECORE=NOT_TESTED MODEL_WIRE=UNCHANGED");result=0;
done:o_destroy(other);o_destroy(o);gd_destroy(g);return result;
}
