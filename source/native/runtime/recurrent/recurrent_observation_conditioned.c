#include "recurrent_observation_conditioned.h"

/*
 * Address-conditioned advisory observation.
 *
 * External serialization is mandatory.
 * Caller-owned objects must not overlap.
 *
 * No context payload access.
 * No independent owner or commit authority.
 * No additional retained state.
 */
int ro_observe_conditioned(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
) {
    if (!workspaces || !binding || !view ||
        !observation || !diagnostic)
        return RO_INVALID;

    ro_observation q=*observation;

    if (q.lane>=RO_LANES ||
        q.cell>=RO_KEYS)
        return RO_INVALID;

    const ro_workspace *w=&workspaces[q.lane];

    if (w->state.cells!=w->cells ||
        w->state.stamps!=w->stamps ||
        w->state.keys!=RO_KEYS ||
        w->state.values!=RO_VALUES)
        return RO_STATE;

    rb_result previous;

    int rc=rb_resolve(
        binding,view,
        q.lane,q.cell,&previous
    );

    if (rc!=RB_OK && rc!=RB_ABSENT) {
        diagnostic->binding_status=rc;
        diagnostic->numerical_status=0;
        return RO_BINDING_REFUSED;
    }

    /*
     * Do not turn an invalid erase parameter
     * into a valid numerical operation.
     */
    if (q.erase<=1u &&
        (rc==RB_ABSENT ||
         previous.address!=q.address))
        q.erase=1u;

    return ro_observe_sparse(
        workspaces,binding,view,
        &q,diagnostic
    );
}
