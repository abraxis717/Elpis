#ifndef ELPIS_RECURRENT_BINDING_PRIVATE_H
#define ELPIS_RECURRENT_BINDING_PRIVATE_H

#include "recurrent_binding.h"

/* Internal, read-only, externally serialized. */
int rb_view_status(
    const rb_plane *p,
    const ha_view *v
);

/*
 * Private prepare/publication boundary.
 *
 * Prepare is read-only.
 * Publication requires successful preparation against
 * the same state and view under uninterrupted owner
 * serialization.
 *
 * No independent execution authority is granted.
 */
int rb_prepare_activate(
    const rb_plane *, const ha_view *);
void rb_publish_activate(
    rb_plane *, const ha_view *);

int rb_prepare_sync(
    const rb_plane *, const ha_view *);
void rb_publish_sync(
    rb_plane *, const ha_view *);

int rb_prepare_retire(const rb_plane *);
void rb_publish_retire(rb_plane *);

#endif
