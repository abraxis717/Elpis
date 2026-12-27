#ifndef ELPIS_HECS_CONTROL_H
#define ELPIS_HECS_CONTROL_H

#include "hecs_identify.h"

/*
 * Identification must belong to the currently
 * published coefficient bank.
 *
 * rho is the desired unsaturated closed-loop
 * contraction, restricted to [0,1).
 *
 * No state mutation or execution authority.
 */
hecs_status hecs_feedback_compensated(
    const hecs_identification *id,
    const hecs_state *state,
    const hecs_state *target,
    double rho,
    double action_limit,
    double *out
);

#endif
