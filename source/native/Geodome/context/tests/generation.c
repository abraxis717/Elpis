/* SPDX-License-Identifier: Apache-2.0 */

#define main gdc_prior_fault_main
#include "faults.c"
#undef main

static void generation_arm(uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_mapping first, second, current, bad;

    CHECK(gdc_create(size, &d) == GDC_OK);

    CHECK(gdc_publish(d, 0, 1, 0, d->revision)
          == GDC_OK);

    CHECK(gdc_publish(d, 1, 1, size, d->revision)
          == GDC_OK);

    CHECK(gdc_resolve_mapping(d, 0, &first)
          == GDC_OK);

    CHECK(gdc_resolve_mapping(d, size, &second)
          == GDC_OK);

    CHECK(first.generation == 2);
    CHECK(second.generation == 3);

    /*
     * Unrelated publication preserves both mappings.
     */
    CHECK(gdc_publish(d, 256, 2, 0, d->revision)
          == GDC_OK);

    CHECK(gdc_validate_mapping(d, &first) == GDC_OK);
    CHECK(gdc_validate_mapping(d, &second) == GDC_OK);

    /*
     * Relocation invalidates only the affected page.
     */
    CHECK(gdc_publish(d, 0, 3, 500, d->revision)
          == GDC_OK);

    CHECK(gdc_validate_mapping(d, &first)
          == GDC_STALE);

    CHECK(gdc_validate_mapping(d, &second)
          == GDC_OK);

    CHECK(gdc_resolve_mapping(d, 0, &current)
          == GDC_OK);

    CHECK(current.generation == d->revision);

    /*
     * Complete mapping identity must be validated.
     */
    bad = current;
    ++bad.offset;
    CHECK(gdc_validate_mapping(d, &bad) == GDC_STALE);

    bad = current;
    ++bad.region;
    CHECK(gdc_validate_mapping(d, &bad) == GDC_STALE);

    bad = current;
    --bad.available;
    CHECK(gdc_validate_mapping(d, &bad) == GDC_STALE);

    /*
     * Remove and restore exactly the same locator.
     * The old mapping must remain stale.
     */
    CHECK(gdc_remove(d, 0, d->revision) == GDC_OK);

    CHECK(gdc_validate_mapping(d, &current)
          == GDC_STALE);

    CHECK(gdc_publish(d, 0, 3, 500, d->revision)
          == GDC_OK);

    CHECK(gdc_validate_mapping(d, &current)
          == GDC_STALE);

    CHECK(gdc_validate_mapping(d, &second)
          == GDC_OK);

    /*
     * Complete leaf destruction and recreation.
     */
    CHECK(gdc_resolve_mapping(d, 256u * size, &current)
          == GDC_OK);

    CHECK(gdc_remove(d, 256, d->revision) == GDC_OK);

    CHECK(gdc_publish(d, 256, 2, 0, d->revision)
          == GDC_OK);

    CHECK(gdc_validate_mapping(d, &current)
          == GDC_STALE);

    /*
     * One batch revision, shared by modified pages.
     */
    const gdc_change changes[] = {
        {7, 100, 0},
        {8, 200, 2},
        {9, 300, 512}
    };

    uint64_t previous = d->revision;

    CHECK(gdc_apply(d, changes, 3, previous)
          == GDC_OK);

    CHECK(d->revision == previous + 1u);

    for (unsigned i = 0; i < 3; ++i) {
        CHECK(gdc_resolve_mapping(
            d, changes[i].page * size, &current)
            == GDC_OK);

        CHECK(current.generation == d->revision);
    }

    CHECK(gdc_validate_mapping(d, &second)
          == GDC_OK);

    /*
     * Mapping resolution and validation allocate nothing.
     */
    uint64_t calls = alloc_calls;
    uint64_t frees = free_calls;

    for (unsigned i = 0; i < 10000; ++i) {
        CHECK(gdc_resolve_mapping(d, size, &current)
              == GDC_OK);

        CHECK(gdc_validate_mapping(d, &current)
              == GDC_OK);
    }

    CHECK(alloc_calls == calls);
    CHECK(free_calls == frees);

    invariant(d);

    gdc_destroy(d);
    CHECK(live_blocks == 0);

    printf("GENERATION PAGE=%u "
           "UNRELATED_PUBLICATION=PASS "
           "RELOCATION=PASS "
           "ABA_REFUSAL=PASS "
           "LEAF_RECREATION=PASS "
           "BATCH_GENERATION=PASS "
           "LOOKUP_ALLOCATIONS=0\n", size);
}

typedef struct {
    uint64_t region;
    uint64_t offset;
    uint64_t generation;
} oracle_page;

static void random_batch_arm(uint32_t size,
                             uint32_t seed)
{
    gdc_directory *d = NULL;

    CHECK(gdc_create(size, &d) == GDC_OK);

    oracle_page *oracle =
        calloc(d->pages, sizeof(*oracle));

    CHECK(oracle != NULL);

    uint32_t state = seed;
    uint64_t revision = 1;
    uint64_t operations = 0;
    uint64_t rejected = 0;

    for (uint32_t t = 0; t < 10000u; ++t) {
        gdc_change changes[32];
        uint32_t count = 1u + random32(&state) % 32u;
        uint32_t start =
            random32(&state) % (d->pages - count + 1u);

        gdc_mapping saved;
        uint32_t probe = random32(&state) % d->pages;

        gdc_status saved_rc = gdc_resolve_mapping(
            d, probe * size, &saved);

        for (uint32_t i = 0; i < count; ++i) {
            uint32_t p = start + i;

            changes[i].page = p;

            if (oracle[p].region &&
                random32(&state) % 3u == 0) {

                changes[i].region = 0;
                changes[i].offset = 0;

            } else {
                changes[i].region =
                    1u + random32(&state);

                changes[i].offset =
                    random32(&state);
            }
        }

        /*
         * Periodically submit a stale transaction.
         * Verify complete authoritative state conservation.
         */
        if (t % 31u == 0) {
            uint64_t hash = fingerprint(d);
            gdc_stats before = stats(d);

            CHECK(gdc_apply(
                d, changes, count, revision - 1u)
                == GDC_STALE);

            CHECK(hash == fingerprint(d));
            equal_stats(before, stats(d));

            ++rejected;
        }

        CHECK(gdc_apply(
            d, changes, count, revision) == GDC_OK);

        ++revision;
        operations += count;

        CHECK(d->revision == revision);

        for (uint32_t i = 0; i < count; ++i) {
            uint32_t p = changes[i].page;

            oracle[p].region = changes[i].region;
            oracle[p].offset = changes[i].offset;

            oracle[p].generation =
                changes[i].region ? revision : 0;
        }

        if (saved_rc == GDC_OK) {
            gdc_status expected =
                probe >= start && probe < start + count
                ? GDC_STALE : GDC_OK;

            CHECK(gdc_validate_mapping(d, &saved)
                  == expected);
        } else {
            CHECK(saved_rc == GDC_ABSENT);
        }

        for (uint32_t i = 0; i < count; ++i) {
            uint32_t p = changes[i].page;
            gdc_mapping current;

            gdc_status rc = gdc_resolve_mapping(
                d, p * size, &current);

            if (oracle[p].region) {
                CHECK(rc == GDC_OK);

                CHECK(current.region == oracle[p].region);
                CHECK(current.offset == oracle[p].offset);

                CHECK(current.generation ==
                      oracle[p].generation);
            } else {
                CHECK(rc == GDC_ABSENT);
            }
        }

        if (t % 1024u == 0)
            invariant(d);
    }

    invariant(d);

    /*
     * Exhaustive final comparison with independent oracle.
     */
    for (uint32_t p = 0; p < d->pages; ++p) {
        gdc_mapping current;

        gdc_status rc = gdc_resolve_mapping(
            d, p * size, &current);

        if (oracle[p].region) {
            CHECK(rc == GDC_OK);

            CHECK(current.region == oracle[p].region);
            CHECK(current.offset == oracle[p].offset);

            CHECK(current.generation ==
                  oracle[p].generation);
        } else {
            CHECK(rc == GDC_ABSENT);
        }
    }

    printf("RANDOM_BATCH PAGE=%u SEED=%u "
           "TRANSACTIONS=10000 "
           "OPERATIONS=%" PRIu64 " "
           "STALE_REFUSALS=%" PRIu64 " "
           "METADATA=%zu ORACLE=PASS\n",
           size, seed, operations,
           rejected, d->metadata);

    free(oracle);
    gdc_destroy(d);

    CHECK(live_blocks == 0);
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
        generation_arm(sizes[i]);

        for (unsigned j = 0; j < 3; ++j)
            random_batch_arm(sizes[i], seeds[j]);
    }

    CHECK(live_blocks == 0);

    puts("GENERATION_ARMS=6/6");
    puts("RANDOM_BATCH_ARMS=18/18");
    puts("RANDOM_BATCH_TRANSACTIONS=180000");
    puts("LIVE_COMPONENT_BLOCKS=0");
    puts("GDC_GENERATION_QUALIFICATION=PASS");

    return 0;
}
