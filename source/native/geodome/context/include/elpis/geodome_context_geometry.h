/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_CONTEXT_GEOMETRY_H
#define ELPIS_GEODOME_CONTEXT_GEOMETRY_H

#include <elpis/geodome.h>
#include <elpis/geodome_context.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Reference geometric placement, version 1.
 *
 * Not a semantic placement policy.
 * Not a physical locator.
 * Not a payload lease.
 *
 * The ordinal distinguishes logical byte positions
 * sharing a canonical geometric vertex.
 */
#define GDC_GEOMETRY_VERSION 1u

typedef struct {
    uint32_t code;
    uint32_t ordinal;
} gdc_geometric_address;

/*
 * Encode a logical byte position using the canonical
 * Geodome vertex/code authority.
 */
gd_status gdc_geometry_encode(
    const gd_index *geometry,
    uint32_t address,
    gdc_geometric_address *out);

/*
 * Recover the original logical byte position.
 * Unoccupied geometric codes and out-of-range
 * ordinals are rejected.
 */
gd_status gdc_geometry_decode(
    const gd_index *geometry,
    const gdc_geometric_address *address,
    uint32_t *out);

/*
 * Resolve a geometric address to a current directory
 * mapping. Geometry does not own payload storage.
 *
 * Geometry errors are translated to GDC_RANGE.
 */
gdc_status gdc_geometry_resolve(
    const gd_index *geometry,
    const gdc_directory *directory,
    const gdc_geometric_address *address,
    gdc_mapping *out);

#ifdef __cplusplus
}
#endif

#endif
