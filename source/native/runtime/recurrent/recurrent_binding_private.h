#ifndef ELPIS_RECURRENT_BINDING_PRIVATE_H
#define ELPIS_RECURRENT_BINDING_PRIVATE_H

#include "recurrent_binding.h"

/* Internal, read-only, externally serialized. */
int rb_view_status(
    const rb_plane *p,
    const ha_view *v
);

#endif
