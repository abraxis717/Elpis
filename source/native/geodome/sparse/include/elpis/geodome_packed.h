/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_PACKED_H
#define ELPIS_GEODOME_PACKED_H

#include <elpis/geodome.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDP_BITS 18u
#define GDP_ARRAY_BYTES \
    ((GD_VERTICES * GDP_BITS + 7u) / 8u)

typedef struct gdp_index gdp_index;

/*
 * Transitional constructor.
 * Imports the qualified canonical identity.
 * Does not retain or borrow the reference index.
 */
gd_status gdp_create(
    const gd_index *reference,
    gdp_index **out);


/*
 * Canonical packed image version 1.
 * Byte-level representation, independent of host endian.
 * No dense reference is needed for import.
 */
#define GDP_IMAGE_VERSION 1u
#define GDP_IMAGE_BYTES (2u * GDP_ARRAY_BYTES)

gd_status gdp_export_v1(
    const gdp_index *g,
    uint8_t *out,
    size_t bytes);

gd_status gdp_import_v1(
    const uint8_t *image,
    size_t bytes,
    gdp_index **out);

void gdp_destroy(gdp_index *g);

size_t gdp_payload_bytes(const gdp_index *g);

gd_status gdp_vertex_code(
    const gdp_index *g,
    uint32_t vertex,
    uint32_t *code);

gd_status gdp_resolve_code(
    const gdp_index *g,
    uint32_t code,
    uint32_t *vertex);

gd_status gdp_prefix_count(
    const gdp_index *g,
    uint32_t depth,
    uint32_t code,
    uint32_t *count);

gd_status gdp_prefix_page(
    const gdp_index *g,
    uint32_t depth,
    uint32_t code,
    uint32_t offset,
    uint32_t limit,
    uint32_t *out,
    uint32_t *count);

/*
 * Borrow immutable image storage. The caller
 * must preserve its contents and lifetime.
 */
gd_status gdp_borrow_v1(
    const uint8_t *image,
    size_t bytes,
    gdp_index **out);

size_t gdp_handle_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
