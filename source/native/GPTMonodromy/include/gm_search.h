#ifndef ELPIS_GM_SEARCH_H
#define ELPIS_GM_SEARCH_H

#include "m0.h"
#include <stdint.h>

enum {
    GMS_CAP=1024,
    GMS_HASH_CAP=2048
};

enum {
    GMS_OK=0,
    GMS_INVALID=1,
    GMS_INVARIANT=2
};

enum {
    GMS_FOUND=1,
    GMS_EXHAUSTED=2,
    GMS_STATE_LIMIT=3,
    GMS_ARC_LIMIT=4
};

/*
 * Sparse lifted state.
 * Parent indexes reconstruct the word.
 */
typedef struct {
    uint32_t vertex;
    uint32_t arc;
    uint16_t parent;
    uint16_t depth;
    uint8_t op;
    uint8_t reserved[3];
} gms_node;

typedef struct {
    gms_node nodes[GMS_CAP];
    uint16_t slots[GMS_HASH_CAP];
} gms_workspace;

typedef struct {
    uint32_t origin_code;
    uint32_t target_code;
    uint32_t initial_sheet;
    uint32_t required_op;
    uint32_t max_depth;
    uint32_t max_states;
    uint32_t max_arcs;
} gms_request;

typedef struct {
    uint32_t outcome;
    uint32_t discovered;
    uint32_t expanded;
    uint32_t examined_arcs;
    uint32_t length;
    m0_route route;
    uint32_t arcs[M0_CAP];
} gms_result;

int gms_search(
    const gd_index *,
    const gms_request *,
    gms_workspace *,
    gms_result *
);

typedef int (*gms_meter_fn)(
    void *,uint64_t,uint64_t
);

int gms_search_metered(
    const gd_index *,
    const gms_request *,
    gms_workspace *,
    gms_result *,
    gms_meter_fn,
    void *
);

#endif
