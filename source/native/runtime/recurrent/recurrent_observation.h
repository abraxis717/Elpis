#ifndef ELPIS_RECURRENT_OBSERVATION_H
#define ELPIS_RECURRENT_OBSERVATION_H

#include <stdint.h>
#include "ersa_lazy.h"
#include "recurrent_binding.h"

enum {
    RO_KEYS=60,
    RO_VALUES=16,
    RO_LANES=12,

    RO_OK=0,
    RO_INVALID=970,
    RO_STATE=971,
    RO_BINDING_REFUSED=972,
    RO_NUMERICAL_REFUSED=973
};

typedef struct {
    el_state state;
    uint64_t stamps[RO_KEYS];
    float cells[RO_KEYS*RO_VALUES];
} ro_workspace;

typedef struct {
    uint32_t lane;
    uint32_t cell;
    uint64_t address;

    float retain;
    unsigned erase;
    unsigned write;

    float value[RO_VALUES];
} ro_observation;

typedef struct {
    int binding_status;
    int numerical_status;
} ro_diagnostic;

int ro_init(ro_workspace *workspace);

int ro_observe_reference(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
);

#endif
