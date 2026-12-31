#ifndef ELPIS_RECURRENT_OBSERVATION_SPARSE_H
#define ELPIS_RECURRENT_OBSERVATION_SPARSE_H

#include "recurrent_observation.h"

typedef struct {
    el_state descriptor;
    uint64_t stamp;
    float cell[RO_VALUES];
    rb_entry entry;
} ros_backup;

int ro_observe_sparse(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
);

#endif
