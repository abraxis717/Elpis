#include "../include/gm_anchor.h"

#include <math.h>
#include <string.h>

/* Qualified physical anchor identities.
   Not derived from integer address coordinates. */
static const uint32_t pairs[GM_AXES][2]={
    {0,3},{1,2},{4,7},{5,6},{8,11},{9,10}
};

static double gm_anchor_dot_internal(const double a[3],const double b[3])
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

static int gm_anchor_unit_internal(
    const gd_index *g,uint32_t v,double out[3])
{
    if(gd_xyz(g,v,out)!=GD_OK)
        return GM_GEOMETRY;

    double n=sqrt(gm_anchor_dot_internal(out,out));

    if(!isfinite(n)||n<=0.0)
        return GM_GEOMETRY;

    for(unsigned i=0;i<3;i++)
        out[i]/=n;

    return GM_OK;
}

int gm_anchor_vertex(
    uint32_t axis,uint32_t polarity,uint32_t *out)
{
    if(!out||axis>=GM_AXES||polarity>=2)
        return GM_INVALID;

    *out=pairs[axis][polarity];

    return GM_OK;
}

int gm_anchor_descriptor(
    const gd_index *g,uint32_t vertex,int8_t out[GM_AXES])
{
    if(!g||!out||vertex>=GD_VERTICES)
        return GM_INVALID;

    double x[3];
    int8_t next[GM_AXES];

    int rc=gm_anchor_unit_internal(g,vertex,x);

    if(rc)return rc;

    for(unsigned i=0;i<GM_AXES;i++){
        double a[3];

        rc=gm_anchor_unit_internal(g,pairs[i][0],a);

        if(rc)return rc;

        long long h=llround(127.0*gm_anchor_dot_internal(x,a));

        if(h < -127 || h > 127)
            return GM_GEOMETRY;

        next[i]=(int8_t)h;
    }

    memcpy(out,next,sizeof next);

    return GM_OK;
}

/* Internal step with an already resolved target vector. */
static int gm_anchor_step_internal(
    const gd_index *g,uint32_t vertex,
    const double target[3],
    uint32_t *next,uint32_t *arc)
{
    uint32_t neighbors[6],n=0;

    if(gd_neighbors(g,vertex,neighbors,&n)!=GD_OK)
        return GM_GEOMETRY;

    if(n!=5&&n!=6)
        return GM_GEOMETRY;

    double x[3];

    int rc=gm_anchor_unit_internal(g,vertex,x);

    if(rc)return rc;

    double initial=gm_anchor_dot_internal(x,target);
    double best=-2.0;
    uint32_t chosen=UINT32_MAX;

    for(unsigned i=0;i<n;i++){
        double y[3];

        rc=gm_anchor_unit_internal(g,neighbors[i],y);

        if(rc)return rc;

        double score=gm_anchor_dot_internal(y,target);

        if(score>best+1e-14||
           (fabs(score-best)<=1e-14&&
            neighbors[i]<chosen)){
            best=score;
            chosen=neighbors[i];
        }
    }

    if(chosen==UINT32_MAX||best<=initial+1e-14)
        return GM_STALLED;

    uint32_t edge;

    if(gd_arc_id(g,vertex,chosen,&edge)!=GD_OK)
        return GM_GEOMETRY;

    *next=chosen;
    *arc=edge;

    return GM_OK;
}

int gm_anchor_step(
    const gd_index *g,uint32_t vertex,uint32_t axis,
    uint32_t polarity,uint32_t *next,uint32_t *arc)
{
    if(!g||!next||!arc||next==arc||vertex>=GD_VERTICES)
        return GM_INVALID;

    uint32_t target;

    int rc=gm_anchor_vertex(axis,polarity,&target);

    if(rc)return rc;

    if(vertex==target)
        return GM_STALLED;

    double a[3];

    rc=gm_anchor_unit_internal(g,target,a);

    if(rc)return rc;

    return gm_anchor_step_internal(g,vertex,a,next,arc);
}

int gm_anchor_word(
    const gd_index *g,uint32_t origin,uint32_t axis,
    uint32_t polarity,uint32_t budget,gm_anchor_route *out)
{
    if(!g||!out||origin>=GD_VERTICES||budget>GM_WORD_CAP)
        return GM_INVALID;

    gm_anchor_route next={0};

    int rc=gm_anchor_vertex(
        axis,polarity,&next.destination);

    if(rc)return rc;

    double a[3];

    rc=gm_anchor_unit_internal(g,next.destination,a);

    if(rc)return rc;

    next.endpoint=origin;

    while(next.length<budget&&
          next.endpoint!=next.destination){
        uint32_t vertex,arc;

        rc=gm_anchor_step_internal(g,next.endpoint,a,&vertex,&arc);

        if(rc)return rc;

        next.arcs[next.length++]=arc;
        next.endpoint=vertex;
    }

    next.complete=(next.endpoint==next.destination);

    *out=next;

    return GM_OK;
}
