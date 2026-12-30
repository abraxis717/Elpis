/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_EDGE_RANK_H
#define ELPIS_GEODOME_EDGE_RANK_H

#include <elpis/geodome_procedural.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDE_BLOCK 32u

#define GDE_COUNT_BYTES \
    ((GD_VERTICES*3u+7u)/8u)

#define GDE_BLOCKS \
    ((GD_VERTICES+GDE_BLOCK-1u)/GDE_BLOCK)

#define GDE_CHECKPOINTS (GDE_BLOCKS+1u)

typedef struct gde_index gde_index;

/*
 * Immutable edge-rank index.
 *
 * Constructed exclusively from procedural adjacency.
 * No dense topology or edge list is required.
 *
 * Caller serializes index lifetime.
 */

gd_status gde_create(gde_index **out);

void gde_destroy(gde_index *g);

size_t gde_payload_bytes(const gde_index *g);

/*
 * Canonical undirected edge:
 * ascending lexicographic endpoint ordering.
 */
gd_status gde_edge_id(
    const gde_index *g,
    uint32_t u,
    uint32_t v,
    uint32_t *edge);

gd_status gde_edge_endpoints(
    const gde_index *g,
    uint32_t edge,
    uint32_t *lo,
    uint32_t *hi);

/*
 * Directed arc:
 * 2*edge + (source > destination).
 */

gd_status gde_adjacency(
    const gde_index *g,
    uint32_t source,
    uint32_t neighbors[6],
    uint32_t arcs[6],
    uint32_t *count);

gd_status gde_arc_id(
    const gde_index *g,
    uint32_t source,
    uint32_t destination,
    uint32_t *arc);

gd_status gde_arc_endpoints(
    const gde_index *g,
    uint32_t arc,
    uint32_t *source,
    uint32_t *destination);

#ifdef __cplusplus
}
#endif

#endif
