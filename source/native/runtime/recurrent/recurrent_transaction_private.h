#ifndef ELPIS_RECURRENT_TRANSACTION_PRIVATE_H
#define ELPIS_RECURRENT_TRANSACTION_PRIVATE_H

#include "recurrent_observation_sparse.h"
#include "recurrent_plane.h"
#include <string.h>

_Static_assert(
    sizeof(ros_backup)==144u,
    "Sparse rollback ABI drift"
);

/*
 * Private serialized transaction helpers.
 *
 * The caller must validate workspace identity,
 * binding entry, and cell index.
 *
 * Restore only to the same workspace and
 * binding entry from which capture occurred.
 */
static inline void ros_capture(
    const ro_workspace *w,
    const rb_entry *entry,
    unsigned cell_index,
    ros_backup *backup
) {
    memcpy(
        &backup->descriptor,
        &w->state,
        sizeof(w->state)
    );

    backup->stamp=w->stamps[cell_index];

    memcpy(
        backup->cell,
        &w->cells[cell_index*RO_VALUES],
        sizeof(backup->cell)
    );

    memcpy(
        &backup->entry,
        entry,
        sizeof(*entry)
    );
}

static inline void ros_restore(
    ro_workspace *w,
    rb_entry *entry,
    unsigned cell_index,
    const ros_backup *backup
) {
    memcpy(
        &w->state,
        &backup->descriptor,
        sizeof(w->state)
    );

    w->stamps[cell_index]=backup->stamp;

    memcpy(
        &w->cells[cell_index*RO_VALUES],
        backup->cell,
        sizeof(backup->cell)
    );

    memcpy(
        entry,
        &backup->entry,
        sizeof(*entry)
    );
}

/*
 * RuntimeCore-private lifecycle transaction boundary.
 * Preparation must precede all effectful publication.
 * Publication is infallible under the same serialized
 * owner transaction.
 */
int rl_prepare_activate(
    const rp_plane *, const ha_view *);
void rl_publish_activate(
    rp_plane *, const ha_view *);

int rl_prepare_sync(
    const rp_plane *, const ha_view *);
void rl_publish_sync(
    rp_plane *, const ha_view *);

int rl_prepare_retire(const rp_plane *);
void rl_publish_retire(rp_plane *);

#endif
