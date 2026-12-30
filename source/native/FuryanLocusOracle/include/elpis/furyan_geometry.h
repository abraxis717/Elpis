#ifndef ELPIS_FURYAN_GEOMETRY_H
#define ELPIS_FURYAN_GEOMETRY_H

#include "elpis/furyan_locus.h"
#include "gm_ports.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FL_GEOMETRY_ABI 1u

/*
 * Explicit injective operation-to-port mapping.
 *
 * The mapping does not change abstract R1 lane semantics.
 * Physical ports are not reserved by this descriptor.
 */

typedef struct {
    uint32_t abi;
    uint32_t operation_count;
    uint8_t port_index[FL_MAX_OPERATIONS];
} fl_port_binding;

typedef struct {
    uint32_t operation;
    uint32_t rank;
    gm_physical_port port;
} fl_physical_operation;

fl_status fl_binding_validate(
    const gd_index *geometry,
    const fl_problem *problem,
    const fl_port_binding *binding
);

/*
 * Resolve one operation from an independently verified
 * certificate. No execution or resource admission.
 * Output is unchanged on failure.
 */
fl_status fl_bound_operation(
    const gd_index *geometry,
    const fl_problem *problem,
    const fl_port_binding *binding,
    const fl_certificate *certificate,
    uint32_t operation,
    fl_physical_operation *out
);

#ifdef __cplusplus
}
#endif

#endif
