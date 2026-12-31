#ifndef ELPIS_RECURRENT_BINDING_H
#define ELPIS_RECURRENT_BINDING_H

#include <stdint.h>
#include <stddef.h>

#include "harp_batch_direct.h"
#include "harp_address.h"

enum {
    RB_LANES = 12,
    RB_CELLS = 60,
    RB_CAPACITY = RB_LANES * RB_CELLS,

    RB_OK = 0,
    RB_INVALID = 900,
    RB_INACTIVE = 901,
    RB_FOREIGN = 902,
    RB_STALE = 903,
    RB_ABSENT = 904,
    RB_EXHAUSTED = 905,
    RB_STATE = 906
};

typedef struct {
    uint64_t address;
    uint64_t epoch;
    uint64_t observed_revision;
    uint32_t observations;
    uint32_t valid;
} rb_entry;

typedef struct {
    rb_entry entries[RB_LANES][RB_CELLS];

    ha_view current;

    uint64_t owner;
    uint64_t epoch;
    uint64_t revision_floor;

    uint32_t active;
    uint32_t reserved;
} rb_plane;

typedef struct {
    uint64_t address;
    uint64_t observed_revision;
    uint32_t observations;
    uint32_t reserved;
} rb_result;

/*
 * Plane must be zero-initialized once.
 * All subsequent calls require external serialization.
 *
 * The supplied HARP views are borrowed observations.
 * This module does not authenticate RuntimeCore
 * coordinates or grant execution authority.
 */

int rb_activate(rb_plane *p, const ha_view *v);

int rb_sync(rb_plane *p, const ha_view *v);

int rb_retire(rb_plane *p);

int rb_observe(
    rb_plane *p,
    const ha_view *v,
    unsigned lane,
    unsigned cell,
    uint64_t address
);

int rb_resolve(
    const rb_plane *p,
    const ha_view *v,
    unsigned lane,
    unsigned cell,
    rb_result *out
);

#endif
