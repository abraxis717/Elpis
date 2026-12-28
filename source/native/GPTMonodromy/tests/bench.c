#define _POSIX_C_SOURCE 200809L
#include "m0.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#define N 1024
#define BATCH 32
static uint8_t dense[GD_ARCS],edge[GD_EDGES];
static volatile unsigned sink;
static uint64_t now(void){
    struct timespec t;
    assert(!clock_gettime(CLOCK_MONOTONIC,&t));
    return (uint64_t)t.tv_sec*1000000000+t.tv_nsec;
}
static int cmp(const void *x,const void *y){
    double a=*(const double *)x,b=*(const double *)y;
    return (a>b)-(a<b);
}
static void report(const char *arm,unsigned n,double *samples){
    for(unsigned i=0;i<N;i++)printf("RAW %s %u %u %.4f\n",arm,n,i,samples[i]);
    qsort(samples,N,sizeof(double),cmp);
    printf("NS %s %u %.3f %.3f %.3f\n",arm,n,samples[511],samples[972],samples[1013]);
}
enum {DIRECT,ENDPOINT,FSM,I,G,M,DENSE,EDGE,ARMS};
static const char *names[]={"direct","endpoint","fsm","identity","gauge","monodromy","dense","edge"};
/* Every path-dependent arm validates each endpoint. Direct gets the
 * answer's physical code and channel as inputs and performs no walk. */
static unsigned run(gd_index *g,unsigned arm,const m0_request *w,const m0_route *known){
    uint32_t v;
    if(arm==DIRECT){
        assert(known->sheet<3&&!gd_resolve_code(g,known->code,&v));
        return 3*v+known->sheet;
    }
    if(arm>=I&&arm<=M){
        m0_request q=*w;
        q.profile=arm-I+1;
        m0_route r;
        assert(!m0_resolve(g,&q,&r));
        return 3*r.vertex+r.sheet;
    }
    unsigned op=0,s=w->sheet;
    assert(w->abi==1&&w->profile==3&&s<3&&w->length<=M0_CAP&&(!w->length||w->arcs));
    assert(!gd_resolve_code(g,w->code,&v));
    for(unsigned i=0;i<w->length;i++){
        uint32_t u,b,a=w->arcs[i];
        assert(!gd_arc_endpoints(g,a,&u,&b)&&v==u);
        v=b;
        if(arm==FSM){
            if(a/2==61&&s!=2)s=1-s;
            else if(a/2==1248&&s!=0)s=3-s;
        }else if(arm==DENSE||arm==EDGE){
            unsigned p=arm==DENSE?dense[a]:edge[a/2];
            if(arm==EDGE&&(a&1))assert(!m0_inverse(p,&p));
            assert(!m0_then(op,p,&op));
        }
    }
    uint32_t c;
    assert(!gd_vertex_code(g,v,&c));
    if(arm==DENSE||arm==EDGE)assert(!m0_apply(op,s,&s));
    return 3*v+s;
}
int main(void){
    gd_index *g;
    uint64_t t=now();
    assert(!gd_create(&g));
    printf("INIT_US index %.3f payload=%zu\n",(now()-t)/1e3,gd_payload_bytes(g));
    t=now();
    for(unsigned i=0;i<GD_ARCS;i++){
        unsigned p;
        assert(!m0_label(g,3,i,&p));dense[i]=p;
    }
    printf("INIT_US dense %.3f\n",(now()-t)/1e3);
    t=now();
    for(unsigned i=0;i<GD_EDGES;i++){
        unsigned p;
        assert(!m0_label(g,3,2*i,&p));edge[i]=p;
    }
    printf("INIT_US edge %.3f\n",(now()-t)/1e3);
    for(unsigned i=0;i<GD_ARCS;i++){
        unsigned x=edge[i/2];
        if(i&1)assert(!m0_inverse(x,&x));
        assert(dense[i]==x);
    }
    const unsigned lens[]={0,1,3,8,32,128,M0_CAP};
    uint32_t path[M0_CAP],cycle[]={0,122,3,4,2496,7};
    for(unsigned i=0;i<M0_CAP;i++)path[i]=cycle[i%6];
    double samples[ARMS][N];
    for(unsigned l=0;l<sizeof lens/sizeof *lens;l++){
        unsigned n=lens[l];
        m0_request q={1,3,0,0,n,path};
        m0_route known;
        assert(!m0_resolve(g,&q,&known));
        for(unsigned i=0;i<N+32;i++){
            for(unsigned j=0;j<ARMS;j++){
                unsigned arm=(j+i)%ARMS;
                unsigned result=0;
                t=now();
                for(unsigned k=0;k<BATCH;k++)result+=run(g,arm,&q,&known);
                uint64_t dt=now()-t;
                sink^=result;
                if(i>=32)samples[arm][i-32]=(double)dt/BATCH;
                if(arm==FSM||arm==M||arm==DENSE||arm==EDGE||arm==DIRECT)
                    assert(result==BATCH*(3*known.vertex+known.sheet));
                else assert(result/BATCH/3==known.vertex);
            }
        }
        for(unsigned a=0;a<ARMS;a++)report(names[a],n,samples[a]);
    }
    for(unsigned a=0;a<5;a++){
        uint32_t seed=17,op=0;
        for(unsigned i=0;i<N;i++){
            t=now();
            for(unsigned j=0;j<512;j++){
                seed=1664525u*seed+1013904223u;
                unsigned k=seed%GD_ARCS;
                if(a==0)assert(!m0_then(op,k%6,&op));
                if(a==1)assert(!m0_label(g,3,k,&op));
                if(a==2)op=dense[k];
                if(a==3){op=edge[k/2];if(k&1)assert(!m0_inverse(op,&op));}
                if(a==4)op=k;
                sink^=op;
            }
            samples[0][i]=(now()-t)/512.;
        }
        const char *labels[]={"compose","arc","dense_random","edge_random","rng"};
        report(labels[a],1,samples[0]);
    }
    gd_destroy(g);
}
