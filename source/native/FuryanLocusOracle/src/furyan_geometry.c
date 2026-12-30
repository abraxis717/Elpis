#include "elpis/furyan_geometry.h"

#include <stddef.h>

_Static_assert(
    FL_MAX_OPERATIONS == GM_PORT_COUNT,
    "physical binding capacity"
);

_Static_assert(
    GM_PORT_COUNT <= 64u,
    "port occupancy mask"
);

fl_status fl_binding_validate(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b
)
{
    uint64_t occupied = 0;
    uint32_t i;
    fl_status status = fl_validate(p);

    if (status != FL_OK)
        return status;

    if (!g || !b ||
        b->abi != FL_GEOMETRY_ABI ||
        b->operation_count != p->operation_count)
        return FL_INVALID;

    for (i = 0; i < b->operation_count; ++i) {
        unsigned index = b->port_index[i];
        uint64_t bit;
        gm_port_key key;
        gm_physical_port port;

        if (index >= GM_PORT_COUNT)
            return FL_INVALID;

        bit = UINT64_C(1) << index;

        if ((occupied & bit) != 0u)
            return FL_INVALID;

        if (gm_port_decode(index,&key) != GM_OK ||
            gm_port_resolve(g,key,&port) != GM_OK)
            return FL_INVALID;

        occupied |= bit;
    }

    return FL_OK;
}

fl_status fl_bound_operation(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_certificate *c,
    uint32_t operation,
    fl_physical_operation *out
)
{
    fl_physical_operation next;
    gm_port_key key;
    fl_status status;

    if (!out)
        return FL_INVALID;

    status = fl_binding_validate(g,p,b);

    if (status != FL_OK)
        return status;

    if (operation >= p->operation_count)
        return FL_INVALID;

    status = fl_verify(p,c);

    if (status != FL_OK)
        return status;

    if (gm_port_decode(
            b->port_index[operation],&key) != GM_OK ||
        gm_port_resolve(
            g,key,&next.port) != GM_OK)
        return FL_INVALID;

    next.operation = operation;
    next.rank = c->ranks[operation];

    *out = next;

    return FL_OK;
}
