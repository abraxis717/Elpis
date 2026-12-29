#ifndef ELPIS_HECS_TYPED_ADMISSION_H
#define ELPIS_HECS_TYPED_ADMISSION_H

#include <stdint.h>
#include "hecs_funnel.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Native owner coordinate.
 * Exact lineage comparison; never truncate or hash it.
 * No coefficient-bank dependency.
 */
typedef struct {
    uint8_t session[32];
    uint64_t instance;
    uint64_t generation;
    uint8_t state_root[32];
    uint64_t store_instance;
    uint64_t revision;
} hecs_native_coordinate;

typedef enum {
    HECS_NATIVE_COMMIT = 1,
    HECS_NATIVE_MODE = 2
} hecs_native_operation;

typedef struct {
    hecs_native_coordinate coordinate;
    uint64_t admission_revision;
    uint64_t transaction;
    uint32_t operation;
    uint32_t mode;
} hecs_native_request;

/*
 * Both callbacks belong exclusively to the trusted owner.
 * sample must read actual current authority.
 * apply must be synchronous and all-or-nothing.
 *
 * A nonzero apply result means no authoritative mutation.
 * No pointer retention, yielding or reentry.
 */
typedef int (*hecs_native_sample_fn)(
    void *owner,
    hecs_native_coordinate *coordinate,
    uint64_t *transaction
);

typedef int (*hecs_native_apply_fn)(
    void *owner,
    const hecs_native_request *request
);

hecs_funnel_status hecs_native_observe(
    hecs_funnel_state *state,
    void *owner,
    hecs_native_sample_fn sample,
    uint32_t operation,
    uint32_t mode,
    hecs_native_request *out
);

hecs_funnel_status hecs_native_admit(
    hecs_funnel_state *state,
    void *owner,
    hecs_native_sample_fn sample,
    hecs_native_apply_fn apply,
    const hecs_native_request *request
);

#ifdef __cplusplus
}
#endif

/*
 * Explicit local numerical effect.
 * Does not change the governor's global mode.
 */
#define HECS_NATIVE_LOCAL_REFINEMENT 0x100u
#define HECS_NATIVE_PROPAGATION 0x101u

#endif
