/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_PROCEDURAL_H
#define ELPIS_GEODOME_PROCEDURAL_H

#include <elpis/geodome.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Immutable frequency-120 Geodome geometry.
 *
 * No topology constructor.
 * No dynamic allocation.
 * No retained per-vertex or per-face arrays.
 */

gd_status gdq_xyz(uint32_t vertex, double out[3]);

gd_status gdq_face(uint32_t face, uint32_t out[3]);


/*
 * Ascending canonical vertex IDs.
 * Exactly five or six neighbors.
 * No dynamic allocation or retained adjacency.
 */
gd_status gdq_neighbors(
    uint32_t vertex,
    uint32_t out[6],
    uint32_t *count);

gd_status gdq_degree(
    uint32_t vertex,
    uint32_t *degree);

size_t gdq_static_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
