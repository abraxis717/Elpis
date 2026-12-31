#ifndef ELPIS_RECURRENT_CANDIDATES_H
#define ELPIS_RECURRENT_CANDIDATES_H

#include <stdint.h>
#include <stddef.h>
#include "recurrent_binding.h"

enum {
    RC_LIMIT = 32,
    RC_MAX_LOCI = 36,
    RC_OK = 0,
    RC_INVALID = 950,
    RC_NUMERICAL = 951,
    RC_INVARIANT = 952
};

enum {
    RC_READY = 0,
    RC_NO_PREDICTION = 1,
    RC_NO_RESIDENT_BINDING = 2,
    RC_OVERFLOW_ABSTENTION = 3
};

/*
 * Borrowed projection of the qualified cp_query
 * and pp_proposal interfaces.
 *
 * No independent numerical prediction authority.
 */
typedef struct {
    uint16_t observed;
    uint8_t cell[RB_LANES];
    uint16_t predicted[2];
    float score[2];
} rc_query;

typedef struct {
    uint64_t address;
    float bilateral;
    float triangular;
    uint16_t bilateral_lanes;
    uint16_t triangular_lanes;
    uint32_t support;
} rc_candidate;

typedef struct {
    rc_candidate candidate[RC_LIMIT];
    uint32_t count;
    uint32_t disposition;
    uint32_t examined;
    uint32_t resolved;
    uint32_t absent;
    uint32_t duplicates;
    uint32_t unique;
    uint32_t reserved;
} rc_result;

/*
 * Read-only advisory construction.
 *
 * External serialization is required.
 * The view is not an authenticated owner snapshot.
 * Successful output is not an execution admission.
 *
 * Output must not overlap any input object.
 */
int rc_construct(
    const rb_plane *plane,
    const ha_view *view,
    const rc_query *query,
    rc_result *out
);

#endif
