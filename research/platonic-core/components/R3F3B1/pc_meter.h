/* DEV-only conservative reservation ledger, independent of production ABI. */
#ifndef PC_METER_H
#define PC_METER_H
#include <stdint.h>
#include <string.h>
enum { PC_M_TRIALS, PC_M_JAC, PC_M_SUBSETS, PC_M_FALLBACK_ROWS, PC_M_PREDICT, PC_M_N };
typedef struct { uint64_t v[PC_M_N]; } pc_meter_vector;
typedef struct { pc_meter_vector limit,used; unsigned configured; } pc_meter;
/* R3F1: eight steps; at most 1+4+2*20 trials, 4+1 Jacobians,
 * 4*16 active sets, 12*4 fallback row visits per step. 1024 predict
 * calls conservatively includes trial margin/loss and all extra gates.
 * These are upper-bound reservations, not elapsed time or FLOP counts. */
static const pc_meter_vector pc_episode_cost={{360,40,512,384,1024}};
static inline int pc_meter_configure(pc_meter *m,const pc_meter_vector *limit){
    if(!m||!limit||m->configured)return 0;
    for(unsigned i=0;i<PC_M_N;i++)if(limit->v[i]>64u*pc_episode_cost.v[i])return 0;
    m->limit=*limit;m->configured=1;return 1;
}
static inline int pc_meter_reserve(pc_meter *m){
    if(!m||!m->configured)return 0;
    for(unsigned i=0;i<PC_M_N;i++)if(m->used.v[i]>m->limit.v[i]||pc_episode_cost.v[i]>m->limit.v[i]-m->used.v[i])return 0;
    for(unsigned i=0;i<PC_M_N;i++)m->used.v[i]+=pc_episode_cost.v[i];
    return 1;
}
#endif
