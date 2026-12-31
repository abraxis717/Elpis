#ifndef ELPIS_ASSOCIATION_H
#define ELPIS_ASSOCIATION_H
#include <stdint.h>

enum {
    HG_N=12,
    HG_E=30,
    HG_F=20,
    HG_M=50,
    HG_R=60,
    HG_STEPS=1024
};

enum {
    HG_OK=0,
    HG_INVALID=1,
    HG_RANGE=2,
    HG_EXHAUSTED=3
};

typedef struct {
    uint64_t tick;
    uint64_t half_epoch;
    uint64_t stamp[HG_M];
    float weight[HG_M];
} hg_state;

int hg_step(hg_state *,const float *,float);
int hg_readout(const hg_state *,const float *,unsigned,float *);
#endif
