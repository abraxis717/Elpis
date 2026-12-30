#ifndef ELPIS_GM_PORTS_H
#define ELPIS_GM_PORTS_H

#include "gm_anchor.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GM_PORTS_PER_ANCHOR 5u
#define GM_PORT_COUNT 60u
#define GM_PORT_ABI 1u

/*
 * Canonical port index:
 *     axis * 10 + polarity * 5 + port
 *
 * Port zero is the smallest outgoing arc ID.
 * Remaining ports follow positive outward cyclic order.
 */

typedef struct {
    uint32_t axis;
    uint32_t polarity;
    uint32_t port;
} gm_port_key;

typedef struct {
    gm_port_key key;
    uint32_t anchor;
    uint32_t neighbor;
    uint32_t arc;
} gm_physical_port;

/*
 * Enumerate five physical ports from the existing geometry.
 * No independent topology or retained allocation.
 * Output is unchanged on failure.
 */
int gm_ports_at(
    const gd_index *geometry,
    uint32_t axis,
    uint32_t polarity,
    gm_physical_port out[GM_PORTS_PER_ANCHOR]
);

int gm_port_resolve(
    const gd_index *geometry,
    gm_port_key key,
    gm_physical_port *out
);

int gm_port_from_arc(
    const gd_index *geometry,
    uint32_t arc,
    gm_physical_port *out
);

int gm_port_encode(
    gm_port_key key,
    uint32_t *out
);

int gm_port_decode(
    uint32_t index,
    gm_port_key *out
);

#ifdef __cplusplus
}
#endif

#endif
