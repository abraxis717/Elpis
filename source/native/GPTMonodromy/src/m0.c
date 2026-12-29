#include "m0.h"
/* Lexicographic IDs. compose[p][q] acts by q after p. */
static const uint8_t action[6][3]={
    {0,1,2},{0,2,1},{1,0,2},{1,2,0},{2,0,1},{2,1,0}
};
static const uint8_t compose[6][6]={
    {0,1,2,3,4,5},{1,0,3,2,5,4},{2,4,0,5,1,3},
    {3,5,1,4,0,2},{4,2,5,0,3,1},{5,3,4,1,2,0}
};
static const uint8_t inv[6]={0,1,2,4,3,5};
/* Canonical even arc numbers, oriented low to high. */
static const uint32_t chord[2]={122,2496};
static const uint8_t voltage[2]={2,1};

int m0_then(unsigned p,unsigned q,unsigned *out){
    if(!out||p>=6||q>=6)return GD_RANGE;
    *out=compose[p][q];
    return 0;
}
int m0_inverse(unsigned p,unsigned *out){
    if(!out||p>=6)return GD_RANGE;
    *out=inv[p];
    return 0;
}
int m0_apply(unsigned p,unsigned s,unsigned *out){
    if(!out||p>=6||s>=3)return GD_RANGE;
    *out=action[p][s];
    return 0;
}
static unsigned label(unsigned profile,uint32_t arc,uint32_t u,uint32_t v){
    if(profile==M0_G)return compose[inv[u%6]][v%6];
    if(profile==M0_M){
        for(unsigned i=0;i<2;i++){
            if((arc&~1u)==chord[i])
                return (arc&1u)?inv[voltage[i]]:voltage[i];
        }
    }
    return 0;
}
int m0_label(const gd_index *g,unsigned profile,uint32_t arc,unsigned *out){
    uint32_t u,v;
    if(!out||profile<M0_I||profile>M0_M||
       gd_arc_endpoints(g,arc,&u,&v))return GD_RANGE;
    *out=label(profile,arc,u,v);
    return 0;
}
int m0_resolve(const gd_index *g,const m0_request *q,m0_route *out){
    if(!g||!q||!out||q->abi!=M0_ABI||q->profile<M0_I||q->profile>M0_M||
       q->sheet>=3||q->length>M0_CAP||(q->length&&!q->arcs))return GD_RANGE;
    m0_route next={0};
    int rc=gd_resolve_code(g,q->code,&next.vertex);
    if(rc)return rc;
    for(uint32_t i=0;i<q->length;i++){
        uint32_t u,v,a=q->arcs[i];
        if(gd_arc_endpoints(g,a,&u,&v))return GD_RANGE;
        if(next.vertex!=u)return GD_NONEDGE;
        next.op=compose[next.op][label(q->profile,a,u,v)];
        next.vertex=v;
    }
    next.sheet=action[next.op][q->sheet];
    if(gd_vertex_code(g,next.vertex,&next.code))return GD_INVARIANT;
    *out=next;
    return 0;
}

/* Internal helper for already validated physical arcs. */
unsigned m0_known_arc_label(
    uint32_t arc,uint32_t u,uint32_t v)
{
    return label(M0_M,arc,u,v);
}
