#include "elpis/furyan_symmetry.h"

#include <stddef.h>

fl_status fl_rotate_binding(
    const gd_index *g,
    const gm_a5_action *a,
    const fl_problem *p,
    const fl_port_binding *b,
    uint32_t element,
    fl_port_binding *out
)
{
    fl_port_binding next={0};
    fl_status status;
    unsigned i;

    if (!out || !a || element>=GM_A5_ORDER)
        return FL_INVALID;

    status=fl_binding_validate(g,p,b);

    if (status!=FL_OK)
        return status;

    next.abi=FL_GEOMETRY_ABI;
    next.operation_count=b->operation_count;

    for (i=0;i<b->operation_count;++i) {
        uint32_t image;

        if (gm_a5_apply(
                a,element,b->port_index[i],
                &image)!=GM_OK)
            return FL_INVALID;

        next.port_index[i]=(uint8_t)image;
    }

    status=fl_binding_validate(g,p,&next);

    if (status!=FL_OK)
        return status;

    *out=next;

    return FL_OK;
}
