#ifndef ELPIS_EXPERIMENTAL_ERSA_LAZY_H
#define ELPIS_EXPERIMENTAL_ERSA_LAZY_H

#include "ersa_cell.h"
#include <stdint.h>

enum {
    EL_EXHAUSTED = 4
};

/*
 * Caller-owned volatile state.
 *
 * One timestamp per column.
 * No independent context or geometry ownership.
 *
 * The backing matrix, timestamp array and
 * external value/output buffers must be disjoint.
 *
 * Initialize from a finite FP32 matrix.
 * Preserve round-to-nearest and gradual underflow.
 */

typedef struct {
    float *cells;
    uint64_t *stamps;

    uint64_t epoch;
    uint64_t reset_epoch;

    unsigned keys;
    unsigned values;
} el_state;

int el_init(
    el_state *s,
    float *cells,
    size_t cell_count,
    uint64_t *stamps,
    size_t stamp_count,
    unsigned keys,
    unsigned values
);

int el_step(
    el_state *s,
    unsigned address,
    float retain,
    unsigned erase,
    unsigned write,
    const float *value,
    size_t value_count
);

int el_read(
    const el_state *s,
    unsigned address,
    float *out,
    size_t out_count
);

float el_decay(float x, uint64_t steps);

#endif
