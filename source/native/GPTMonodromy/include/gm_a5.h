#ifndef ELPIS_GM_A5_H
#define ELPIS_GM_A5_H

#include "gm_ports.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GM_A5_ORDER 60u
#define GM_A5_IDENTITY 0u

/*
 * Caller-owned derived geometry representation.
 *
 * Element g is the unique proper rotation mapping
 * reference port zero onto port g.
 *
 * image[g][p] is the physical port image of p.
 *
 * Construct through gm_a5_build. The caller must retain
 * the result unchanged for its borrowed lifetime.
 * This is not a serialized or revision-bound authority.
 */

typedef struct {
    uint8_t image[GM_A5_ORDER][GM_PORT_COUNT];
} gm_a5_action;

int gm_a5_build(
    const gd_index *geometry,
    gm_a5_action *out
);

int gm_a5_apply(
    const gm_a5_action *action,
    uint32_t element,
    uint32_t port,
    uint32_t *out
);

/*
 * Composition convention:
 * then(p,q) = q composed with p.
 */
int gm_a5_then(
    const gm_a5_action *action,
    uint32_t p,
    uint32_t q,
    uint32_t *out
);

int gm_a5_inverse(
    const gm_a5_action *action,
    uint32_t element,
    uint32_t *out
);

#ifdef __cplusplus
}
#endif

#endif
