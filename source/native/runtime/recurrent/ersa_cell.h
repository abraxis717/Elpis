#ifndef ELPIS_EXPERIMENTAL_ERSA_CELL_H
#define ELPIS_EXPERIMENTAL_ERSA_CELL_H

#include <stddef.h>

enum {
    EC_OK = 0,
    EC_INVALID = 1,
    EC_RANGE = 2,
    EC_DOMAIN = 3
};

#define EC_MAX_K 256u
#define EC_MAX_V 64u

/*
 * Experimental column-major state:
 *
 * state[key * value_width + value_index]
 *
 * State and value storage must be disjoint.
 * Caller owns all storage and serialization.
 *
 * No allocation, geometry ownership,
 * transaction authority or persistence.
 */

int ec_step(
    float *state,
    size_t state_count,
    unsigned keys,
    unsigned values,
    unsigned address,
    float retain,
    unsigned erase,
    unsigned write,
    const float *value,
    size_t value_count
);

int ec_read(
    const float *state,
    size_t state_count,
    unsigned keys,
    unsigned values,
    unsigned address,
    float *out,
    size_t out_count
);

#endif
