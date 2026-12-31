#ifndef ELPIS_RECURRENT_PLANE_H
#define ELPIS_RECURRENT_PLANE_H

#include <stdint.h>
#include "recurrent_observation.h"
#include "recurrent_candidates.h"
#include "association.h"

enum {
    CR_OK=0,
    CR_INVALID=1000,
    CR_BINDING=1001,
    CR_OBSERVATION=1002,
    CR_ACTIVATION=1003,
    CR_ASSOCIATION=1004,
    CR_STATE=1005
};
enum {
    CP_N=12,
    CP_K=60,
    CP_V=16,
    CP_CELLS=CP_K*CP_V,
    CP_STEPS=512,
    CP_ROTATIONS=60
};
enum {
    CP_OK=0,
    CP_INVALID=100,
    CP_RANGE=101,
    CP_NUMERICAL=102
};
enum {
    PP_OK=0,
    PP_INVALID=200,
    PP_RANGE=201,
    PP_NUMERICAL=202
};
enum {
    RP_OK=0,
    RP_INVALID=980,
    RP_BINDING=981,
    RP_NUMERICAL=982,
    RP_PROPOSAL=983,
    RP_CANDIDATE=984,
    RP_STATE=985
};
enum {
    RL_OK=0,
    RL_INVALID=990,
    RL_BINDING=991,
    RL_STATE=992
};

typedef struct {
    uint16_t observed;
    uint8_t address[CP_N];
} cp_query;

typedef struct {
    uint16_t mask;
    uint16_t count;
    float score;
} pp_domain;

typedef struct {
    ro_workspace lane[RO_LANES];
    rb_plane binding;
    hg_state association;
} rp_plane;

typedef struct {
    rc_result candidates;
    uint16_t observed;
    uint16_t eligible;
    uint32_t numerical_reads;
    uint32_t binding_reads;
} rp_result;

typedef struct {
    ro_observation observation;
    cp_query co_observed;
    float association_retain;
} cr_event;

typedef struct {
    uint16_t eligible;
    uint16_t reinforced;
    uint32_t numerical_reads;
    uint32_t binding_reads;
} cr_metrics;

int rl_activate(
    rp_plane *p,
    const ha_view *view
);

int rl_sync(
    rp_plane *p,
    const ha_view *view
);

int rl_retire(rp_plane *p);

int cr_observe(
    rp_plane *p,
    const ha_view *view,
    const cr_event *event,
    cr_metrics *out
);

int rp_predict(
    const rp_plane *p,
    const ha_view *view,
    const cp_query *query,
    rp_result *out
);

#endif
