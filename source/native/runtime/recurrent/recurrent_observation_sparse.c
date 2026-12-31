#include "recurrent_transaction_private.h"
#include "recurrent_observation_sparse.h"

#include <string.h>

/*
 * Experimental serialized transaction.
 *
 * The original kernels remain the sole
 * numerical and binding implementations.
 *
 * This implementation requires the
 * qualified single-cell mutation footprint.
 *
 * No concurrent observer, callback or
 * reentrant access is permitted.
 */
int ro_observe_sparse(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
) {
    if (!workspaces || !binding || !view ||
        !observation || !diagnostic)
        return RO_INVALID;

    const ro_observation q=*observation;

    if (q.lane>=RO_LANES ||
        q.cell>=RO_KEYS)
        return RO_INVALID;

    ro_workspace *w=&workspaces[q.lane];

    if (w->state.cells!=w->cells ||
        w->state.stamps!=w->stamps ||
        w->state.keys!=RO_KEYS ||
        w->state.values!=RO_VALUES)
        return RO_STATE;

    /* Column selected by shared helper. */

    rb_entry *entry=
        &binding->entries[q.lane][q.cell];

    ros_backup backup;

    ros_capture(w,entry,q.cell,&backup);

    int br=rb_observe(
        binding,
        view,
        q.lane,
        q.cell,
        q.address
    );

    if (br!=RB_OK) {
        memcpy(
            entry,
            &backup.entry,
            sizeof(*entry)
        );

        diagnostic->binding_status=br;
        diagnostic->numerical_status=0;

        return RO_BINDING_REFUSED;
    }

    int nr=el_step(
        &w->state,
        q.cell,
        q.retain,
        q.erase,
        q.write,
        q.value,
        RO_VALUES
    );

    if (nr!=0) {
        ros_restore(w,entry,q.cell,&backup);

        diagnostic->binding_status=br;
        diagnostic->numerical_status=nr;

        return RO_NUMERICAL_REFUSED;
    }

    diagnostic->binding_status=RB_OK;
    diagnostic->numerical_status=0;

    return RO_OK;
}
