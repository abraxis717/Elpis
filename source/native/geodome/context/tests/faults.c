/* SPDX-License-Identifier: Apache-2.0 */

/*
 * White-box qualification only.
 * Never include this fixture in the production archive.
 */

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", \
                __LINE__, #x); \
        exit(1); \
    } \
} while (0)

static uint64_t alloc_calls;
static uint64_t free_calls;
static uint64_t live_blocks;
static uint64_t fail_at;

static void *fault_calloc(size_t n, size_t width)
{
    void *p;

    ++alloc_calls;

    if (fail_at && alloc_calls == fail_at)
        return NULL;

    p = calloc(n, width);

    if (p)
        ++live_blocks;

    return p;
}

static void fault_free(void *p)
{
    if (p) {
        CHECK(live_blocks > 0);
        --live_blocks;
        ++free_calls;
    }

    free(p);
}

#define calloc fault_calloc
#define free fault_free

#include "../src/geodome_context.c"

#undef calloc
#undef free

static void arm_failure(uint64_t relative)
{
    fail_at = alloc_calls + relative;
}

static void disarm_failure(void)
{
    fail_at = 0;
}

static gdc_stats stats(const gdc_directory *d)
{
    gdc_stats s;

    CHECK(gdc_inspect(d, &s) == GDC_OK);

    return s;
}

static void equal_stats(gdc_stats a, gdc_stats b)
{
    CHECK(a.revision == b.revision);
    CHECK(a.metadata_bytes == b.metadata_bytes);
    CHECK(a.page_bytes == b.page_bytes);
    CHECK(a.logical_pages == b.logical_pages);
    CHECK(a.resident_pages == b.resident_pages);
    CHECK(a.allocated_leaves == b.allocated_leaves);
}

static uint64_t mix(uint64_t h, uint64_t x)
{
    h ^= x;
    return h * UINT64_C(1099511628211);
}

/*
 * Diagnostic fingerprint over logical state.
 * Excludes padding and physical pointer identities.
 */
static uint64_t fingerprint(const gdc_directory *d)
{
    uint64_t h = UINT64_C(14695981039346656037);

    h = mix(h, d->revision);
    h = mix(h, d->metadata);
    h = mix(h, d->resident);
    h = mix(h, d->leaves);

    for (uint32_t i = 0; i < d->roots; ++i) {
        const gdc_leaf *leaf = d->root[i];

        h = mix(h, leaf != NULL);

        if (!leaf)
            continue;

        h = mix(h, leaf->occupied);

        for (uint32_t j = 0; j < LEAF_SIZE; ++j) {
            h = mix(h, leaf->page[j].region);
            h = mix(h, leaf->page[j].offset);
            h = mix(h, leaf->page[j].generation);
        }
    }

    return h;
}

static void invariant(const gdc_directory *d)
{
    uint32_t leaves = 0;
    uint32_t pages = 0;

    size_t bytes = sizeof(*d) +
                   d->roots * sizeof(*d->root);

    for (uint32_t i = 0; i < d->roots; ++i) {
        const gdc_leaf *leaf = d->root[i];

        if (!leaf)
            continue;

        ++leaves;
        bytes += sizeof(*leaf);

        uint32_t occupied = 0;

        for (uint32_t j = 0; j < LEAF_SIZE; ++j) {
            const gdc_descriptor *p = &leaf->page[j];

            if (p->region) {
                CHECK(i * LEAF_SIZE + j < d->pages);
                CHECK(p->generation != 0);
                CHECK(p->generation <= d->revision);
                ++occupied;
            } else {
                CHECK(p->offset == 0);
                CHECK(p->generation == 0);
            }
        }

        CHECK(occupied > 0);
        CHECK(occupied == leaf->occupied);

        pages += occupied;
    }

    CHECK(leaves == d->leaves);
    CHECK(pages == d->resident);
    CHECK(bytes == d->metadata);
    CHECK(bytes <= GDC_DIRECTORY_LIMIT);
}

static void constructor_faults(uint32_t size)
{
    for (uint64_t n = 1; n <= 2; ++n) {
        gdc_directory *d = NULL;

        CHECK(live_blocks == 0);

        arm_failure(n);

        CHECK(gdc_create(size, &d) == GDC_ALLOC);

        disarm_failure();

        CHECK(d == NULL);
        CHECK(live_blocks == 0);
    }

    printf("CONSTRUCTOR_FAULTS PAGE=%u PASS=2/2\n",
           size);
}

static void publication_faults(uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_location loc;

    CHECK(gdc_create(size, &d) == GDC_OK);

    gdc_stats before = stats(d);
    uint64_t hash = fingerprint(d);
    uint64_t blocks = live_blocks;

    arm_failure(1);

    CHECK(gdc_publish(d, 0, 1, 0, before.revision)
          == GDC_ALLOC);

    disarm_failure();

    equal_stats(before, stats(d));
    CHECK(hash == fingerprint(d));
    CHECK(blocks == live_blocks);

    CHECK(gdc_publish(d, 0, 1, 0, d->revision)
          == GDC_OK);

    /*
     * Existing leaf updates must not allocate.
     */
    uint64_t calls = alloc_calls;

    arm_failure(1);

    CHECK(gdc_publish(d, 0, 2, 100, d->revision)
          == GDC_OK);

    CHECK(gdc_publish(d, 1, 2, 200, d->revision)
          == GDC_OK);

    CHECK(alloc_calls == calls);

    disarm_failure();

    before = stats(d);
    hash = fingerprint(d);
    blocks = live_blocks;

    /*
     * Fail publication into every currently absent leaf.
     */
    uint32_t failed = 0;

    for (uint32_t i = 1; i < d->roots; ++i) {
        arm_failure(1);

        CHECK(gdc_publish(
            d, i * LEAF_SIZE, 3, 0, d->revision)
            == GDC_ALLOC);

        disarm_failure();

        equal_stats(before, stats(d));
        CHECK(hash == fingerprint(d));
        CHECK(blocks == live_blocks);

        ++failed;
    }

    CHECK(gdc_resolve(d, 0, d->revision, &loc)
          == GDC_OK);

    CHECK(loc.region == 2);
    CHECK(loc.offset == 100);

    invariant(d);

    printf("PUBLICATION_FAULTS PAGE=%u "
           "ABSENT_LEAF_ARMS=%u ATOMICITY=PASS\n",
           size, failed + 1);

    gdc_destroy(d);
    CHECK(live_blocks == 0);
}

static void revision_exhaustion(uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_location loc;

    CHECK(gdc_create(size, &d) == GDC_OK);

    CHECK(gdc_publish(d, 0, 1, 0, d->revision)
          == GDC_OK);

    /*
     * Inject the boundary condition directly rather than
     * executing UINT64_MAX publication operations.
     */
    d->revision = UINT64_MAX - 1u;

    CHECK(gdc_publish(d, 0, 2, 0, d->revision)
          == GDC_OK);

    CHECK(d->revision == UINT64_MAX);

    gdc_stats before = stats(d);
    uint64_t hash = fingerprint(d);
    uint64_t calls = alloc_calls;

    CHECK(gdc_publish(d, 0, 3, 0, UINT64_MAX)
          == GDC_EXHAUSTED);

    CHECK(gdc_publish(d, 256, 3, 0, UINT64_MAX)
          == GDC_EXHAUSTED);

    CHECK(gdc_remove(d, 0, UINT64_MAX)
          == GDC_EXHAUSTED);

    equal_stats(before, stats(d));
    CHECK(hash == fingerprint(d));
    CHECK(calls == alloc_calls);

    CHECK(gdc_resolve(d, 0, UINT64_MAX, &loc)
          == GDC_OK);

    CHECK(loc.region == 2);

    CHECK(gdc_resolve(d, 0, UINT64_MAX - 1u, &loc)
          == GDC_STALE);

    gdc_destroy(d);
    CHECK(live_blocks == 0);

    printf("REVISION_EXHAUSTION PAGE=%u PASS\n", size);
}

static uint32_t random32(uint32_t *s)
{
    uint32_t x = *s;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;

    *s = x;

    return x;
}

static void randomized_lifecycle(uint32_t size,
                                 uint32_t seed)
{
    gdc_directory *d = NULL;

    CHECK(gdc_create(size, &d) == GDC_OK);

    const uint32_t pages = d->pages;
    const size_t empty = d->metadata;

    /*
     * Independent dense test oracle.
     * Its allocations are not component metadata.
     */
    uint64_t *regions = calloc(pages, sizeof(*regions));
    uint64_t *offsets = calloc(pages, sizeof(*offsets));

    CHECK(regions && offsets);

    uint32_t state = seed;
    uint64_t revision = 1;
    uint32_t resident = 0;

    for (uint32_t i = 0; i < 100000u; ++i) {
        uint32_t p = random32(&state) % pages;
        uint32_t op = random32(&state) % 4u;
        uint64_t region = 1u + random32(&state);
        uint64_t offset = random32(&state);

        gdc_location loc, sentinel;

        memset(&loc, 0xA5, sizeof(loc));
        memcpy(&sentinel, &loc, sizeof(loc));

        if (op == 0u) {
            CHECK(gdc_publish(
                d, p, region, offset, revision)
                == GDC_OK);

            if (!regions[p])
                ++resident;

            regions[p] = region;
            offsets[p] = offset;

            ++revision;

        } else if (op == 1u) {
            gdc_status rc = gdc_remove(d, p, revision);

            if (regions[p]) {
                CHECK(rc == GDC_OK);

                regions[p] = 0;
                offsets[p] = 0;

                --resident;
                ++revision;
            } else {
                CHECK(rc == GDC_ABSENT);
            }

        } else if (op == 2u) {
            uint32_t len = GDC_CAPACITY - p * size;

            if (len > size)
                len = size;

            uint32_t within = random32(&state) % len;

            uint64_t calls = alloc_calls;
            uint64_t frees = free_calls;

            gdc_status rc = gdc_resolve(
                d, p * size + within, revision, &loc);

            CHECK(calls == alloc_calls);
            CHECK(frees == free_calls);

            if (regions[p]) {
                CHECK(rc == GDC_OK);
                CHECK(loc.region == regions[p]);
                CHECK(loc.offset == offsets[p] + within);
                CHECK(loc.available == len - within);
                CHECK(loc.revision == revision);
            } else {
                CHECK(rc == GDC_ABSENT);
                CHECK(memcmp(&loc, &sentinel,
                             sizeof(loc)) == 0);
            }

        } else {
            CHECK(gdc_publish(
                d, p, region, offset, revision - 1u)
                == GDC_STALE);

            CHECK(gdc_remove(d, p, revision - 1u)
                  == GDC_STALE);

            CHECK(gdc_resolve(
                d, p * size, revision - 1u, &loc)
                == GDC_STALE);

            CHECK(memcmp(&loc, &sentinel,
                         sizeof(loc)) == 0);
        }

        CHECK(d->revision == revision);
        CHECK(d->resident == resident);

        if (i % 1024u == 0)
            invariant(d);
    }

    invariant(d);

    /*
     * Verify every logical page against the oracle,
     * including unoccupied pages.
     */
    for (uint32_t p = 0; p < pages; ++p) {
        gdc_location loc;

        gdc_status rc = gdc_resolve(
            d, p * size, revision, &loc);

        if (regions[p]) {
            CHECK(rc == GDC_OK);
            CHECK(loc.region == regions[p]);
            CHECK(loc.offset == offsets[p]);
        } else {
            CHECK(rc == GDC_ABSENT);
        }
    }

    size_t final_metadata = d->metadata;

    for (uint32_t p = 0; p < pages; ++p) {
        if (regions[p]) {
            CHECK(gdc_remove(d, p, revision)
                  == GDC_OK);
            ++revision;
        }
    }

    invariant(d);

    CHECK(d->metadata == empty);
    CHECK(d->resident == 0);
    CHECK(d->leaves == 0);

    free(regions);
    free(offsets);

    gdc_destroy(d);
    CHECK(live_blocks == 0);

    printf("RANDOM_LIFECYCLE PAGE=%u SEED=%u "
           "OPS=100000 FINAL_METADATA=%zu "
           "RECLAIM=PASS ORACLE=PASS\n",
           size, seed, final_metadata);
}

int main(void)
{
    const uint32_t sizes[] = {
        64, 128, 256, 512, 1024, 4096
    };

    const uint32_t seeds[] = {
        7, 123, 40001
    };

    for (unsigned i = 0; i < 6; ++i) {
        constructor_faults(sizes[i]);
        publication_faults(sizes[i]);
        revision_exhaustion(sizes[i]);

        for (unsigned j = 0; j < 3; ++j)
            randomized_lifecycle(sizes[i], seeds[j]);
    }

    CHECK(live_blocks == 0);

    printf("ALLOCATOR_CALLS=%" PRIu64 "\n", alloc_calls);
    printf("FREE_CALLS=%" PRIu64 "\n", free_calls);
    printf("LIVE_COMPONENT_BLOCKS=%" PRIu64 "\n",
           live_blocks);

    puts("CONSTRUCTOR_FAULT_ARMS=12/12");
    puts("REVISION_EXHAUSTION_ARMS=6/6");
    puts("RANDOM_LIFECYCLE_ARMS=18/18");
    puts("RANDOM_LIFECYCLE_OPERATIONS=1800000");
    puts("GDC_FAULT_QUALIFICATION=PASS");

    return 0;
}
