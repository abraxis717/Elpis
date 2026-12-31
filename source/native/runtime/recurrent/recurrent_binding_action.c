#include "recurrent_binding_action.h"

_Static_assert(RB_LANES==12,
               "exceptional workspace domain");

_Static_assert(RB_CELLS==60,
               "canonical port domain");

_Static_assert(sizeof(rb_locus)==8,
               "transformed locus ABI");

int rb_transform_locus(
    const gm_a5_action *action,
    unsigned rotation,
    unsigned lane,
    unsigned cell,
    rb_locus *out
) {
    if (!action || !out ||
        rotation>=60 ||
        lane>=RB_LANES ||
        cell>=RB_CELLS)
        return RB_INVALID;

    uint32_t port=UINT32_MAX;
    uint32_t dst=UINT32_MAX;

    if (gm_a5_apply(
            action,rotation,5u*lane,&port
        )!=GM_OK)
        return RB_STATE;

    if (gm_a5_apply(
            action,rotation,cell,&dst
        )!=GM_OK)
        return RB_STATE;

    if (port>=RB_CELLS ||
        dst>=RB_CELLS)
        return RB_STATE;

    rb_locus result={
        port/5u,
        dst
    };

    *out=result;

    return RB_OK;
}
