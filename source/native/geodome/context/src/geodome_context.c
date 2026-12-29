/* SPDX-License-Identifier: Apache-2.0 */

#include "elpis/geodome_context.h"
#include <stdlib.h>

#define LEAF_BITS 8u
#define LEAF_SIZE (1u << LEAF_BITS)
#define LEAF_MASK (LEAF_SIZE - 1u)

typedef struct {
    uint64_t region;
    uint64_t offset;
    uint64_t generation;
} gdc_descriptor;

typedef struct {
    uint32_t occupied;
    gdc_descriptor page[LEAF_SIZE];
} gdc_leaf;

struct gdc_directory {
    uint64_t revision;
    size_t metadata;
    uint32_t page_bytes;
    uint32_t pages;
    uint32_t roots;
    uint32_t resident;
    uint32_t leaves;
    gdc_leaf **root;
};

static int valid_page_size(uint32_t n)
{
    return n == 64u || n == 128u ||
           n == 256u || n == 512u ||
           n == 1024u || n == 4096u;
}

static uint32_t page_length(const gdc_directory *d,
                            uint32_t page)
{
    uint32_t remaining =
        GDC_CAPACITY - page * d->page_bytes;

    return remaining < d->page_bytes
        ? remaining : d->page_bytes;
}


gdc_status gdc_metadata_plan(
    uint32_t page_bytes,
    size_t *out)
{
    uint32_t pages, roots;
    size_t bytes;

    if (!out || !valid_page_size(page_bytes))
        return GDC_RANGE;

    pages = (GDC_CAPACITY + page_bytes - 1u)
            / page_bytes;

    roots = (pages + LEAF_SIZE - 1u)
            / LEAF_SIZE;

    if (sizeof(gdc_leaf *) >
        (SIZE_MAX - sizeof(gdc_directory))
        / (size_t)roots)
        return GDC_LIMIT;

    bytes = sizeof(gdc_directory) +
            (size_t)roots * sizeof(gdc_leaf *);

    if (bytes > GDC_DIRECTORY_LIMIT)
        return GDC_LIMIT;

    *out = bytes;
    return GDC_OK;
}

gdc_status gdc_create(uint32_t page_bytes,
                      gdc_directory **out)
{
    gdc_directory *d;
    size_t metadata;
    gdc_status status;

    if (!out)
        return GDC_RANGE;

    status = gdc_metadata_plan(page_bytes, &metadata);
    if (status != GDC_OK)
        return status;

    d = calloc(1, sizeof(*d));
    if (!d)
        return GDC_ALLOC;

    d->page_bytes = page_bytes;
    d->pages = (GDC_CAPACITY + page_bytes - 1u)
               / page_bytes;

    d->roots = (d->pages + LEAF_SIZE - 1u)
               / LEAF_SIZE;

    d->root = calloc(d->roots, sizeof(*d->root));

    if (!d->root) {
        free(d);
        return GDC_ALLOC;
    }

    d->metadata = metadata;

    d->revision = 1u;

    *out = d;
    return GDC_OK;
}

void gdc_destroy(gdc_directory *d)
{
    uint32_t i;

    if (!d)
        return;

    for (i = 0; i < d->roots; ++i)
        free(d->root[i]);

    free(d->root);
    free(d);
}

gdc_status gdc_inspect(const gdc_directory *d,
                       gdc_stats *out)
{
    gdc_stats next = {0};

    if (!d || !out)
        return GDC_RANGE;

    next.revision = d->revision;
    next.metadata_bytes = d->metadata;
    next.page_bytes = d->page_bytes;
    next.logical_pages = d->pages;
    next.resident_pages = d->resident;
    next.allocated_leaves = d->leaves;

    *out = next;
    return GDC_OK;
}

gdc_status gdc_publish(gdc_directory *d,
                       uint32_t page,
                       uint64_t region,
                       uint64_t offset,
                       uint64_t expected_revision)
{
    uint32_t hi, lo;
    gdc_leaf *leaf;
    gdc_descriptor *entry;

    if (!d || page >= d->pages || !region)
        return GDC_RANGE;

    if (offset > UINT64_MAX -
                 (page_length(d, page) - 1u))
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    hi = page >> LEAF_BITS;
    lo = page & LEAF_MASK;
    leaf = d->root[hi];

    if (!leaf) {
        if (sizeof(*leaf) >
            GDC_DIRECTORY_LIMIT - d->metadata)
            return GDC_LIMIT;

        leaf = calloc(1, sizeof(*leaf));
        if (!leaf)
            return GDC_ALLOC;

        d->root[hi] = leaf;
        d->metadata += sizeof(*leaf);
        ++d->leaves;
    }

    entry = &leaf->page[lo];

    if (!entry->region) {
        ++leaf->occupied;
        ++d->resident;
    }

    entry->region = region;
    entry->offset = offset;
    entry->generation = d->revision + 1u;
    ++d->revision;

    return GDC_OK;
}

gdc_status gdc_remove(gdc_directory *d,
                      uint32_t page,
                      uint64_t expected_revision)
{
    uint32_t hi, lo;
    gdc_leaf *leaf;

    if (!d || page >= d->pages)
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    hi = page >> LEAF_BITS;
    lo = page & LEAF_MASK;
    leaf = d->root[hi];

    if (!leaf || !leaf->page[lo].region)
        return GDC_ABSENT;

    leaf->page[lo].region = 0;
    leaf->page[lo].offset = 0;
    leaf->page[lo].generation = 0;

    --leaf->occupied;
    --d->resident;

    if (!leaf->occupied) {
        free(leaf);
        d->root[hi] = NULL;
        d->metadata -= sizeof(*leaf);
        --d->leaves;
    }

    ++d->revision;
    return GDC_OK;
}

gdc_status gdc_resolve(const gdc_directory *d,
                       uint32_t address,
                       uint64_t expected_revision,
                       gdc_location *out)
{
    uint32_t page, within;
    const gdc_leaf *leaf;
    const gdc_descriptor *entry;
    gdc_location next = {0};

    if (!d || !out || address >= GDC_CAPACITY)
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    page = address / d->page_bytes;
    within = address % d->page_bytes;

    leaf = d->root[page >> LEAF_BITS];

    if (!leaf)
        return GDC_ABSENT;

    entry = &leaf->page[page & LEAF_MASK];

    if (!entry->region)
        return GDC_ABSENT;

    next.region = entry->region;
    next.offset = entry->offset + within;
    next.revision = d->revision;
    next.available = page_length(d, page) - within;

    *out = next;
    return GDC_OK;
}

/*
 * Transaction preparation allocates only missing leaves.
 * Existing leaves remain untouched until all preparation
 * has succeeded.
 *
 * The serialized owner must exclude concurrent readers
 * and writers throughout this operation.
 */
gdc_status gdc_apply(
    gdc_directory *d,
    const gdc_change *changes,
    size_t count,
    uint64_t expected_revision)
{
    gdc_leaf **pending = NULL;
    size_t needed = 0;
    uint32_t last_missing = UINT32_MAX;
    uint32_t previous = 0;
    size_t i;

    if (!d || (count && !changes))
        return GDC_RANGE;

    if (count > GDC_BATCH_MAX)
        return GDC_LIMIT;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (!count)
        return GDC_OK;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    /*
     * Stage 1: complete validation without allocation
     * or authoritative mutation.
     */
    for (i = 0; i < count; ++i) {
        const gdc_change *c = &changes[i];
        uint32_t hi, lo;
        const gdc_leaf *leaf;

        if (c->page >= d->pages)
            return GDC_RANGE;

        if (i && c->page <= previous)
            return GDC_RANGE;

        previous = c->page;

        hi = c->page >> LEAF_BITS;
        lo = c->page & LEAF_MASK;
        leaf = d->root[hi];

        if (!c->region) {
            if (c->offset)
                return GDC_RANGE;

            if (!leaf || !leaf->page[lo].region)
                return GDC_ABSENT;

        } else {
            if (c->offset > UINT64_MAX -
                (page_length(d, c->page) - 1u))
                return GDC_RANGE;

            if (!leaf && hi != last_missing) {
                ++needed;
                last_missing = hi;
            }
        }
    }

    /*
     * Conservative peak directory budget:
     * do not credit leaves that may be reclaimed
     * later in the transaction.
     */
    if (needed >
        (GDC_DIRECTORY_LIMIT - d->metadata)
        / sizeof(gdc_leaf))
        return GDC_LIMIT;

    /*
     * Stage 2: prepare all missing leaves.
     * Failure leaves the authoritative directory intact.
     */
    if (needed) {
        pending = calloc(d->roots, sizeof(*pending));

        if (!pending)
            return GDC_ALLOC;

        for (i = 0; i < count; ++i) {
            uint32_t hi = changes[i].page >> LEAF_BITS;

            if (d->root[hi] || pending[hi])
                continue;

            pending[hi] = calloc(1, sizeof(gdc_leaf));

            if (!pending[hi]) {
                uint32_t j;

                for (j = 0; j < d->roots; ++j)
                    free(pending[j]);

                free(pending);
                return GDC_ALLOC;
            }
        }
    }

    /*
     * Stage 3: infallible serialized commit.
     * No allocations or external callbacks beyond
     * this point.
     */
    if (pending) {
        uint32_t j;

        for (j = 0; j < d->roots; ++j) {
            if (!pending[j])
                continue;

            d->root[j] = pending[j];
            d->metadata += sizeof(gdc_leaf);
            ++d->leaves;
        }

        free(pending);
    }

    for (i = 0; i < count; ++i) {
        const gdc_change *c = &changes[i];
        uint32_t hi = c->page >> LEAF_BITS;
        uint32_t lo = c->page & LEAF_MASK;
        gdc_leaf *leaf = d->root[hi];
        gdc_descriptor *entry = &leaf->page[lo];

        if (!c->region) {
            entry->region = 0;
            entry->offset = 0;
            entry->generation = 0;

            --leaf->occupied;
            --d->resident;

        } else {
            if (!entry->region) {
                ++leaf->occupied;
                ++d->resident;
            }

            entry->region = c->region;
            entry->offset = c->offset;
            entry->generation = d->revision + 1u;
        }

        /*
         * Reclaim only after the final operation
         * targeting this leaf.
         */
        if (!leaf->occupied &&
            (i + 1u == count ||
             (changes[i + 1u].page >> LEAF_BITS) != hi)) {

            free(leaf);
            d->root[hi] = NULL;
            d->metadata -= sizeof(gdc_leaf);
            --d->leaves;
        }
    }

    ++d->revision;

    return GDC_OK;
}

gdc_status gdc_resolve_mapping(
    const gdc_directory *d,
    uint32_t address,
    gdc_mapping *out)
{
    uint32_t page, within;
    const gdc_leaf *leaf;
    const gdc_descriptor *entry;
    gdc_mapping next = {0};

    if (!d || !out || address >= GDC_CAPACITY)
        return GDC_RANGE;

    page = address / d->page_bytes;
    within = address % d->page_bytes;

    leaf = d->root[page >> LEAF_BITS];

    if (!leaf)
        return GDC_ABSENT;

    entry = &leaf->page[page & LEAF_MASK];

    if (!entry->region)
        return GDC_ABSENT;

    next.region = entry->region;
    next.offset = entry->offset + within;
    next.generation = entry->generation;
    next.address = address;
    next.available = page_length(d, page) - within;

    *out = next;

    return GDC_OK;
}

gdc_status gdc_validate_mapping(
    const gdc_directory *d,
    const gdc_mapping *mapping)
{
    gdc_mapping current;
    gdc_status rc;

    if (!d || !mapping ||
        !mapping->generation ||
        !mapping->region)
        return GDC_RANGE;

    rc = gdc_resolve_mapping(
        d, mapping->address, &current);

    if (rc == GDC_ABSENT)
        return GDC_STALE;

    if (rc != GDC_OK)
        return rc;

    if (current.generation != mapping->generation ||
        current.region != mapping->region ||
        current.offset != mapping->offset ||
        current.available != mapping->available)
        return GDC_STALE;

    return GDC_OK;
}
