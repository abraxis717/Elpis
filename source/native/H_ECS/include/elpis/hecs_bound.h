#ifndef ELPIS_HECS_BOUND_H
#define ELPIS_HECS_BOUND_H

#include "hecs_publish.h"
#include "hecs_control.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HECS_BOUND_OK=0,
    HECS_BOUND_INVALID=1,
    HECS_BOUND_REVISION=2,
    HECS_BOUND_EMPTY=3,
    HECS_BOUND_UNIDENTIFIED=4,
    HECS_BOUND_NUMERICAL=5
} hecs_bound_status;

typedef struct {
    hecs_revision identity;
    hecs_id_status identification_status;
    hecs_identification identification;
} hecs_bound_control;

/*
 * Trusted caller owns the slot and cache.
 * All operations are serialized.
 * Inputs use normalized coordinates.
 * No execution or component mutation authority.
 */

hecs_bound_status hecs_bound_prepare(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    const hecs_id_limits *id_limits,
    hecs_bound_control *out
);

hecs_bound_status hecs_bound_feedback(
    const hecs_bank_slot *slot,
    const hecs_bound_control *control,
    const hecs_state *state,
    const hecs_state *target,
    double rho,
    double *out
);

#ifdef __cplusplus
}
#endif

#endif
