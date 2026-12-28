/* SPDX-License-Identifier: Apache-2.0 */

/*
 * Reuse the qualified white-box allocator and
 * invariant machinery without modifying it.
 */
#define main gdc_prior_fault_main
#include "faults.c"
#undef main

#include <time.h>

static void batch_arm(uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_location loc;

    CHECK(gdc_create(size, &d) == GDC_OK);

    CHECK(gdc_publish(d, 0, 1, 100, d->revision)
          == GDC_OK);

    CHECK(gdc_publish(d, 512, 2, 200, d->revision)
          == GDC_OK);

    const gdc_change changes[] = {
        {0, 0, 0},
        {3, 300, 1},
        {4, 400, 256},
        {5, 500, 257},
        {0, 0, 512},
        {6, 600, 768}
    };

    gdc_stats before = stats(d);
    uint64_t hash = fingerprint(d);
    uint64_t blocks = live_blocks;

    /*
     * Preparation allocations:
     * pending root array plus two missing leaves.
     */
    for (uint64_t n = 1; n <= 3; ++n) {
        arm_failure(n);

        CHECK(gdc_apply(d, changes, 6, d->revision)
              == GDC_ALLOC);

        disarm_failure();

        equal_stats(before, stats(d));
        CHECK(hash == fingerprint(d));
        CHECK(blocks == live_blocks);

        invariant(d);
    }

    CHECK(gdc_apply(d, changes, 6, d->revision)
          == GDC_OK);

    CHECK(d->revision == before.revision + 1u);
    CHECK(d->resident == 4u);
    CHECK(d->leaves == 3u);

    CHECK(gdc_resolve(d, 0, d->revision, &loc)
          == GDC_ABSENT);

    CHECK(gdc_resolve(d, size, d->revision, &loc)
          == GDC_OK);

    CHECK(loc.region == 3);
    CHECK(loc.offset == 300);

    CHECK(gdc_resolve(d, 512u * size,
                      d->revision, &loc)
          == GDC_ABSENT);

    CHECK(gdc_resolve(d, 768u * size,
                      d->revision, &loc)
          == GDC_OK);

    CHECK(loc.region == 6);
    CHECK(loc.offset == 600);

    invariant(d);

    before = stats(d);
    hash = fingerprint(d);

    const gdc_change duplicate[] = {
        {7, 0, 1}, {8, 0, 1}
    };

    const gdc_change unordered[] = {
        {7, 0, 2}, {8, 0, 1}
    };

    const gdc_change absent[] = {
        {7, 0, 1}, {0, 0, 2}
    };

    const gdc_change overflow[] = {
        {7, 0, 1}, {8, UINT64_MAX, 2}
    };

    const gdc_change invalid_remove[] = {
        {0, 1, 1}
    };

    const gdc_change range[] = {
        {7, 0, d->pages}
    };

    uint64_t calls = alloc_calls;

    CHECK(gdc_apply(d, duplicate, 2, d->revision)
          == GDC_RANGE);

    CHECK(gdc_apply(d, unordered, 2, d->revision)
          == GDC_RANGE);

    CHECK(gdc_apply(d, absent, 2, d->revision)
          == GDC_ABSENT);

    CHECK(gdc_apply(d, overflow, 2, d->revision)
          == GDC_RANGE);

    CHECK(gdc_apply(d, invalid_remove, 1, d->revision)
          == GDC_RANGE);

    CHECK(gdc_apply(d, range, 1, d->revision)
          == GDC_RANGE);

    CHECK(gdc_apply(d, changes, 6, d->revision - 1u)
          == GDC_STALE);

    CHECK(gdc_apply(d, changes, GDC_BATCH_MAX + 1u,
                    d->revision) == GDC_LIMIT);

    CHECK(gdc_apply(d, NULL, 0, d->revision)
          == GDC_OK);

    CHECK(gdc_apply(d, NULL, 1, d->revision)
          == GDC_RANGE);

    CHECK(alloc_calls == calls);
    equal_stats(before, stats(d));
    CHECK(hash == fingerprint(d));

    /*
     * Existing leaf updates require no allocation.
     */
    const gdc_change existing[] = {
        {9, 900, 1},
        {10, 1000, 256},
        {0, 0, 257}
    };

    arm_failure(1);

    CHECK(gdc_apply(d, existing, 3, d->revision)
          == GDC_OK);

    CHECK(alloc_calls == calls);

    disarm_failure();

    invariant(d);

    d->revision = UINT64_MAX;

    before = stats(d);
    hash = fingerprint(d);

    CHECK(gdc_apply(d, existing, 3, UINT64_MAX)
          == GDC_EXHAUSTED);

    equal_stats(before, stats(d));
    CHECK(hash == fingerprint(d));

    gdc_destroy(d);
    CHECK(live_blocks == 0);

    printf("BATCH_ATOMICITY PAGE=%u "
           "FAULTS=3/3 VALIDATION=PASS "
           "SINGLE_REVISION=PASS "
           "EXISTING_LEAF_ALLOCATIONS=0 "
           "RECLAIM=PASS\n", size);
}

static void full_capacity_arm(uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_location loc;

    CHECK(gdc_create(size, &d) == GDC_OK);

    gdc_change *changes =
        calloc(GDC_BATCH_MAX, sizeof(*changes));

    CHECK(changes != NULL);

    size_t empty = d->metadata;
    uint32_t pages = d->pages;
    uint32_t transactions = 0;

    for (uint32_t p = 0; p < pages;) {
        uint32_t n = pages - p;

        if (n > GDC_BATCH_MAX)
            n = GDC_BATCH_MAX;

        for (uint32_t i = 0; i < n; ++i) {
            changes[i].page = p + i;
            changes[i].region = 1;
            changes[i].offset =
                (uint64_t)(p + i) * size;
        }

        uint64_t revision = d->revision;

        CHECK(gdc_apply(d, changes, n, revision)
              == GDC_OK);

        CHECK(d->revision == revision + 1u);

        ++transactions;
        p += n;
    }

    invariant(d);

    CHECK(d->resident == pages);

    size_t full = d->metadata;

    for (uint32_t a = 0; a < GDC_CAPACITY; ++a) {
        CHECK(gdc_resolve(d, a, d->revision, &loc)
              == GDC_OK);

        CHECK(loc.region == 1);
        CHECK(loc.offset == a);
    }

    for (uint32_t p = 0; p < pages;) {
        uint32_t n = pages - p;

        if (n > GDC_BATCH_MAX)
            n = GDC_BATCH_MAX;

        for (uint32_t i = 0; i < n; ++i) {
            changes[i].page = p + i;
            changes[i].region = 0;
            changes[i].offset = 0;
        }

        CHECK(gdc_apply(d, changes, n, d->revision)
              == GDC_OK);

        p += n;
    }

    invariant(d);

    CHECK(d->metadata == empty);
    CHECK(d->resident == 0);
    CHECK(d->leaves == 0);

    free(changes);
    gdc_destroy(d);

    CHECK(live_blocks == 0);

    printf("BATCH_CAPACITY PAGE=%u "
           "BYTES=%u PAGES=%u "
           "PUBLICATION_TRANSACTIONS=%u "
           "FULL_METADATA=%zu "
           "EMPTY_METADATA=%zu PASS\n",
           size, GDC_CAPACITY, pages,
           transactions, full, empty);
}

int main(void)
{
    const uint32_t sizes[] = {
        64, 128, 256, 512, 1024, 4096
    };

    for (unsigned i = 0; i < 6; ++i) {
        batch_arm(sizes[i]);
        full_capacity_arm(sizes[i]);
    }

    CHECK(live_blocks == 0);

    puts("BATCH_FAULT_ARMS=18/18");
    puts("BATCH_CAPACITY_ARMS=6/6");
    puts("BATCH_EXHAUSTIVE_RESOLUTIONS=60000000");
    puts("LIVE_COMPONENT_BLOCKS=0");
    puts("GDC_BATCH_QUALIFICATION=PASS");

    return 0;
}
