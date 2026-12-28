/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_SPARSE_H
#define ELPIS_GEODOME_SPARSE_H

#include <elpis/geodome.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Explicit canonical image constructor.
 *
 * The image is validated and copied into owned
 * immutable storage. No dense reference is needed.
 */
gd_status gdsparse_create(
    const uint8_t *image,
    size_t bytes,
    gd_index **out);

/*
 * Resource planner for the sparse backend.
 */
int ct_index_payload_plan(size_t *out);

#ifdef __cplusplus
}
#endif

#endif
