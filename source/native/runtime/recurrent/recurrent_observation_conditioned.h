#ifndef ELPIS_RECURRENT_OBSERVATION_CONDITIONED_H
#define ELPIS_RECURRENT_OBSERVATION_CONDITIONED_H

#include "recurrent_observation_sparse.h"

int ro_observe_conditioned(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
);

#endif
