/* SPDX-License-Identifier: Apache-2.0 */
#ifndef ELPIS_GEODOME_CONTEXT_H
#define ELPIS_GEODOME_CONTEXT_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GDC_CAPACITY 10000000u
#define GDC_DIRECTORY_LIMIT 4194304u

typedef struct gdc_directory gdc_directory;

typedef enum {
    GDC_OK = 0,
    GDC_RANGE = 1,
    GDC_ALLOC = 2,
    GDC_ABSENT = 3,
    GDC_STALE = 4,
    GDC_EXHAUSTED = 5,
    GDC_LIMIT = 6
} gdc_status;

/*
 * A locator identifies a caller-owned storage region.
 * It is not a pointer, lease or authorization capability.
 *
 * All directory operations must be serialized by the owner.
 * The owner retains responsibility for backing storage lifetime.
 */
typedef struct {
    uint64_t region;
    uint64_t offset;
    uint64_t revision;
    uint32_t available;
} gdc_location;

typedef struct {
    uint64_t revision;
    size_t metadata_bytes;
    uint32_t page_bytes;
    uint32_t logical_pages;
    uint32_t resident_pages;
    uint32_t allocated_leaves;
} gdc_stats;


/*
 * Exact initial directory metadata allocation.
 * No allocation, payload access or directory mutation.
 * Output remains unchanged on failure.
 */
gdc_status gdc_metadata_plan(
    uint32_t page_bytes,
    size_t *out);

gdc_status gdc_create(uint32_t page_bytes,
                      gdc_directory **out);

void gdc_destroy(gdc_directory *d);

gdc_status gdc_inspect(const gdc_directory *d,
                       gdc_stats *out);

/*
 * Publish or relocate one logical page.
 * Region zero is reserved for absent mappings.
 * expected_revision must equal the current directory revision.
 */
gdc_status gdc_publish(gdc_directory *d,
                       uint32_t page,
                       uint64_t region,
                       uint64_t offset,
                       uint64_t expected_revision);

gdc_status gdc_remove(gdc_directory *d,
                      uint32_t page,
                      uint64_t expected_revision);

/*
 * Resolve one logical byte at the requested revision.
 * No allocation or payload access occurs.
 * Output remains unchanged on failure.
 */
gdc_status gdc_resolve(const gdc_directory *d,
                       uint32_t address,
                       uint64_t expected_revision,
                       gdc_location *out);


/*
 * Bounded, serialized, all-or-nothing publication.
 * Operations must be strictly ordered by logical page.
 *
 * region == 0: remove an existing page; offset must be zero.
 * region != 0: publish or relocate a page.
 *
 * A successful nonempty batch advances revision once.
 * An empty batch preserves revision.
 *
 * Caller retains payload ownership and serialization.
 */
#define GDC_BATCH_MAX 4096u

typedef struct {
    uint64_t region;
    uint64_t offset;
    uint32_t page;
} gdc_change;

gdc_status gdc_apply(
    gdc_directory *d,
    const gdc_change *changes,
    size_t count,
    uint64_t expected_revision);


/*
 * A mapping identity is valid only within the lifetime
 * of the directory from which it was obtained.
 *
 * It is not a payload lease, cross-process capability,
 * or proof that the backing region still exists.
 *
 * The serialized owner must maintain region lifetime.
 */
typedef struct {
    uint64_t region;
    uint64_t offset;
    uint64_t generation;
    uint32_t address;
    uint32_t available;
} gdc_mapping;

/*
 * Obtain a current mapping without requiring a
 * whole-directory revision match.
 */
gdc_status gdc_resolve_mapping(
    const gdc_directory *d,
    uint32_t address,
    gdc_mapping *out);

/*
 * Validate the complete mapping identity against
 * current authoritative directory state.
 *
 * Unrelated page publications do not invalidate it.
 * Removal, relocation or republication of its own
 * page invalidates the previous generation.
 */
gdc_status gdc_validate_mapping(
    const gdc_directory *d,
    const gdc_mapping *mapping);


/*
 * Owned physical backing. All operations require
 * external owner serialization.
 *
 * peak_extra_limit bounds additional requested heap
 * bytes, without credit for future reclamation.
 *
 * No physical pointer is returned.
 */
gdc_status gdc_owned_publish(
    gdc_directory *d,
    uint32_t page,
    const void *bytes,
    size_t length,
    uint64_t expected_revision,
    size_t peak_extra_limit);

gdc_status gdc_owned_copy(
    const gdc_directory *d,
    const gdc_mapping *mapping,
    void *out,
    size_t length);

gdc_status gdc_owned_usage(
    const gdc_directory *d,
    size_t *out);

gdc_status gdc_owned_prepare_cost(
    const gdc_directory *d,
    uint32_t page,
    size_t *out);



/*
 * Atomic owned backing transaction.
 *
 * Changes must be strictly ordered by page.
 * PUBLISH requires exactly one logical page of input.
 * RETIRE requires NULL input and zero length.
 *
 * Preparation cost includes temporary transaction storage,
 * new leaf/sidecar metadata and all replacement payloads.
 * No future reclamation credit is granted.
 */

#define GDC_OWNED_PUBLISH 1u
#define GDC_OWNED_RETIRE  2u

typedef struct {
    uint32_t page;
    uint32_t operation;
    const void *bytes;
    size_t length;
} gdc_owned_change;

typedef struct {
    size_t peak_extra_bytes;
    size_t metadata_extra_bytes;
    size_t payload_prepare_bytes;
    size_t workspace_bytes;
} gdc_owned_batch_cost;

gdc_status gdc_owned_batch_plan(
    const gdc_directory *d,
    const gdc_owned_change *changes,
    size_t count,
    uint64_t expected_revision,
    gdc_owned_batch_cost *out);

gdc_status gdc_owned_apply(
    gdc_directory *d,
    const gdc_owned_change *changes,
    size_t count,
    uint64_t expected_revision,
    size_t peak_extra_limit);

#ifdef __cplusplus
}
#endif

#endif
