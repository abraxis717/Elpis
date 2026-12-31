#include "recurrent_observation.h"

#include <stddef.h>
#include <string.h>

int ro_init(ro_workspace *w)
{
    if (!w)
        return RO_INVALID;

    memset(w,0,sizeof(*w));

    return el_init(
        &w->state,
        w->cells,
        RO_KEYS*RO_VALUES,
        w->stamps,
        RO_KEYS,
        RO_KEYS,
        RO_VALUES
    );
}

static int ro_workspace_valid(
    const ro_workspace *w
) {
    return w &&
        w->state.cells==w->cells &&
        w->state.stamps==w->stamps &&
        w->state.keys==RO_KEYS &&
        w->state.values==RO_VALUES;
}

/*
 * Qualification reference only.
 *
 * External serialization is mandatory.
 * No HARP payload access or owner mutation.
 *
 * The complete binding plane and selected
 * numerical workspace are staged locally.
 * No fallible operation follows publication.
 */
int ro_observe_reference(
    ro_workspace workspaces[RO_LANES],
    rb_plane *binding,
    const ha_view *view,
    const ro_observation *observation,
    ro_diagnostic *diagnostic
) {
    if (!workspaces || !binding || !view ||
        !observation || !diagnostic)
        return RO_INVALID;

    /*
     * Copy the request before any publication.
     * Caller must provide nonoverlapping
     * owner, workspace and diagnostic objects.
     */
    const ro_observation request=*observation;

    if (request.lane>=RO_LANES ||
        request.cell>=RO_KEYS)
        return RO_INVALID;

    ro_workspace *live=
        &workspaces[request.lane];

    if (!ro_workspace_valid(live))
        return RO_STATE;

    rb_plane staged_binding;
    ro_workspace staged_workspace;

    memcpy(
        &staged_binding,
        binding,
        sizeof(staged_binding)
    );

    int br=rb_observe(
        &staged_binding,
        view,
        request.lane,
        request.cell,
        request.address
    );

    if (br!=RB_OK) {
        diagnostic->binding_status=br;
        diagnostic->numerical_status=0;
        return RO_BINDING_REFUSED;
    }

    memcpy(
        &staged_workspace,
        live,
        sizeof(staged_workspace)
    );

    staged_workspace.state.cells=
        staged_workspace.cells;

    staged_workspace.state.stamps=
        staged_workspace.stamps;

    int nr=el_step(
        &staged_workspace.state,
        request.cell,
        request.retain,
        request.erase,
        request.write,
        request.value,
        RO_VALUES
    );

    if (nr!=0) {
        diagnostic->binding_status=br;
        diagnostic->numerical_status=nr;
        return RO_NUMERICAL_REFUSED;
    }

    /*
     * Rebase internal pointers before copying
     * the staged workspace into its live locus.
     */
    staged_workspace.state.cells=live->cells;
    staged_workspace.state.stamps=live->stamps;

    memcpy(
        live,
        &staged_workspace,
        sizeof(*live)
    );

    memcpy(
        binding,
        &staged_binding,
        sizeof(*binding)
    );

    diagnostic->binding_status=RB_OK;
    diagnostic->numerical_status=0;

    return RO_OK;
}
