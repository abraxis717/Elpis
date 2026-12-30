/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_context_geometry.h>

gd_status gdc_geometry_encode(
    const gd_index *geometry,
    uint32_t address,
    gdc_geometric_address *out)
{
    gdc_geometric_address next;
    gd_status rc;

    if (!geometry || !out || address >= GDC_CAPACITY)
        return GD_RANGE;

    rc = gd_vertex_code(
        geometry, address % GD_VERTICES, &next.code);

    if (rc != GD_OK)
        return rc;

    next.ordinal = address / GD_VERTICES;

    *out = next;

    return GD_OK;
}

gd_status gdc_geometry_decode(
    const gd_index *geometry,
    const gdc_geometric_address *address,
    uint32_t *out)
{
    uint32_t vertex;
    uint64_t logical;
    gd_status rc;

    if (!geometry || !address || !out)
        return GD_RANGE;

    rc = gd_resolve_code(
        geometry, address->code, &vertex);

    if (rc != GD_OK)
        return rc;

    logical = (uint64_t)address->ordinal *
              GD_VERTICES + vertex;

    if (logical >= GDC_CAPACITY)
        return GD_RANGE;

    *out = (uint32_t)logical;

    return GD_OK;
}

gdc_status gdc_geometry_resolve(
    const gd_index *geometry,
    const gdc_directory *directory,
    const gdc_geometric_address *address,
    gdc_mapping *out)
{
    uint32_t logical;

    if (gdc_geometry_decode(
            geometry, address, &logical) != GD_OK)
        return GDC_RANGE;

    return gdc_resolve_mapping(
        directory, logical, out);
}
