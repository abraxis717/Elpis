#ifndef ELPIS_RECURRENT_BINDING_ACTION_H
#define ELPIS_RECURRENT_BINDING_ACTION_H

#include "recurrent_binding.h"
#include "gm_a5.h"

typedef struct {
    uint32_t lane;
    uint32_t cell;
} rb_locus;

/*
 * Borrow the qualified canonical A5 action.
 * No retained action table or live state rotation.
 *
 * The supplied action must originate from the
 * qualified gm_a5_build authority.
 */
int rb_transform_locus(
    const gm_a5_action *action,
    unsigned rotation,
    unsigned lane,
    unsigned cell,
    rb_locus *out
);

#endif
