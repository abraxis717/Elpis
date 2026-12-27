#ifndef ELPIS_HECS_COMPACT_H
#define ELPIS_HECS_COMPACT_H

#include "hecs.h"

#define HECS_MAX_ALPHABET 256u

/*
 * Borrowed immutable action alphabet and indices.
 * Each candidate contains ceil(horizon/block_steps)
 * indices. The final block may be shorter.
 *
 * Caller serializes access and owns all storage.
 */
typedef struct {
    uint32_t horizon;
    uint32_t candidates;
    uint32_t block_steps;

    const double *alphabet;
    size_t alphabet_count;

    const uint8_t *indices;
    size_t index_count;
} hecs_compact_plan;

hecs_status hecs_evaluate_compact(
    const hecs_bank *bank,
    const hecs_state *initial,
    const hecs_objective *objective,
    const hecs_limits *limits,
    const hecs_compact_plan *plan,
    hecs_result *out
);

#endif
