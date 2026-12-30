#ifndef ELPIS_FURYAN_SYMMETRY_H
#define ELPIS_FURYAN_SYMMETRY_H

#include "elpis/furyan_geometry.h"
#include "gm_a5.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Rotate the physical binding without changing the
 * abstract problem or certificate.
 *
 * This does not rotate external resource occupancy
 * and is not an admission or cache-equivalence proof.
 */
fl_status fl_rotate_binding(
    const gd_index *geometry,
    const gm_a5_action *action,
    const fl_problem *problem,
    const fl_port_binding *binding,
    uint32_t element,
    fl_port_binding *out
);

#ifdef __cplusplus
}
#endif

#endif
