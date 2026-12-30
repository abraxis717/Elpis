/* SPDX-License-Identifier: Apache-2.0 */

#include "elpis/geodome_context.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <inttypes.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", \
                __LINE__, #x); \
        exit(1); \
    } \
} while (0)

#define SAMPLES 1001u
#define BATCH 1024u

static volatile uint64_t sink;

static uint64_t now_ns(void)
{
    struct timespec t;

    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);

    return (uint64_t)t.tv_sec * UINT64_C(1000000000)
           + (uint64_t)t.tv_nsec;
}

static int cmp64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint32_t rng(uint32_t *s)
{
    uint32_t x = *s;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *s = x;
    return x;
}

static void bench(gdc_directory *d,
                  uint64_t revision,
                  uint32_t page_bytes)
{
    uint64_t samples[SAMPLES];
    uint32_t addresses[BATCH];
    uint32_t state = 1234567u;
    gdc_location loc;
    uint64_t checksum = 0;

    for (uint32_t i = 0; i < SAMPLES; ++i) {
        for (uint32_t j = 0; j < BATCH; ++j)
            addresses[j] = rng(&state) % GDC_CAPACITY;

        uint64_t begin = now_ns();

        for (uint32_t j = 0; j < BATCH; ++j) {
            CHECK(gdc_resolve(d, addresses[j],
                              revision, &loc) == GDC_OK);
            checksum += loc.offset;
        }

        samples[i] = now_ns() - begin;
    }

    sink = checksum;

    qsort(samples, SAMPLES,
          sizeof(samples[0]), cmp64);

    double p50 = (double)samples[500] / BATCH;
    double p95 = (double)samples[950] / BATCH;
    double p99 = (double)samples[990] / BATCH;

    printf("LOOKUP_BATCH_NS PAGE=%u "
           "P50=%.3f P95=%.3f P99=%.3f\n",
           page_bytes, p50, p95, p99);

    CHECK(p50 <= 1000.0);
}

static void arm(uint32_t page_bytes)
{
    gdc_directory *d = NULL;
    gdc_stats st;
    gdc_location loc, sentinel;
    uint64_t revision = 1;
    uint32_t pages;
    size_t empty_bytes;

    CHECK(gdc_create(page_bytes, &d) == GDC_OK);
    CHECK(gdc_inspect(d, &st) == GDC_OK);

    pages = st.logical_pages;
    empty_bytes = st.metadata_bytes;

    CHECK(st.resident_pages == 0);
    CHECK(st.allocated_leaves == 0);

    memset(&loc, 0xA5, sizeof(loc));
    memcpy(&sentinel, &loc, sizeof(loc));

    CHECK(gdc_resolve(d, 0, revision, &loc)
          == GDC_ABSENT);

    CHECK(memcmp(&loc, &sentinel, sizeof(loc)) == 0);

    CHECK(gdc_resolve(d, GDC_CAPACITY,
                      revision, &loc) == GDC_RANGE);

    CHECK(gdc_publish(d, pages, 1, 0, revision)
          == GDC_RANGE);

    CHECK(gdc_publish(d, 0, 0, 0, revision)
          == GDC_RANGE);

    CHECK(gdc_publish(d, 0, 1, UINT64_MAX, revision)
          == GDC_RANGE);

    CHECK(gdc_publish(d, 0, 1, 0, revision + 1)
          == GDC_STALE);

    CHECK(gdc_inspect(d, &st) == GDC_OK);
    CHECK(st.revision == revision);
    CHECK(st.metadata_bytes == empty_bytes);

    const uint32_t occupancy[] = {
        1, 10, 25, 50, 100
    };

    uint32_t published = 0;

    for (unsigned k = 0;
         k < sizeof(occupancy)/sizeof(occupancy[0]);
         ++k) {

        uint32_t target =
            (pages * occupancy[k] + 99u) / 100u;

        while (published < target) {
            uint32_t p = published;

            CHECK(gdc_publish(
                d, p, 1,
                (uint64_t)p * page_bytes,
                revision) == GDC_OK);

            ++revision;
            ++published;
        }

        CHECK(gdc_inspect(d, &st) == GDC_OK);
        CHECK(st.resident_pages == target);
        CHECK(st.revision == revision);
        CHECK(st.metadata_bytes <= GDC_DIRECTORY_LIMIT);

        printf("RESIDENCY PAGE=%u OCCUPANCY=%u "
               "PAGES=%u LEAVES=%u METADATA=%zu\n",
               page_bytes, occupancy[k],
               st.resident_pages,
               st.allocated_leaves,
               st.metadata_bytes);
    }

    CHECK(published == pages);

    uint64_t begin = now_ns();

    for (uint32_t a = 0; a < GDC_CAPACITY; ++a) {
        uint32_t remaining = GDC_CAPACITY - a;
        uint32_t span = page_bytes - a % page_bytes;

        if (span > remaining)
            span = remaining;

        CHECK(gdc_resolve(d, a, revision, &loc)
              == GDC_OK);

        CHECK(loc.region == 1);
        CHECK(loc.offset == a);
        CHECK(loc.revision == revision);
        CHECK(loc.available == span);
    }

    printf("EXHAUSTIVE PAGE=%u BYTES=%u "
           "ELAPSED_NS=%" PRIu64 " PASS\n",
           page_bytes, GDC_CAPACITY,
           now_ns() - begin);

    bench(d, revision, page_bytes);

    uint32_t p = pages / 2u;
    uint32_t address = p * page_bytes;
    uint64_t old_revision = revision;

    CHECK(gdc_publish(d, p, 2, 123456,
                      revision) == GDC_OK);
    ++revision;

    memset(&loc, 0xA5, sizeof(loc));

    CHECK(gdc_resolve(d, address,
                      old_revision, &loc) == GDC_STALE);

    CHECK(memcmp(&loc, &sentinel, sizeof(loc)) == 0);

    CHECK(gdc_resolve(d, address, revision, &loc)
          == GDC_OK);

    CHECK(loc.region == 2);
    CHECK(loc.offset == 123456);

    CHECK(gdc_remove(d, p, revision) == GDC_OK);
    ++revision;

    CHECK(gdc_resolve(d, address, revision, &loc)
          == GDC_ABSENT);

    CHECK(gdc_remove(d, p, revision) == GDC_ABSENT);

    CHECK(gdc_publish(d, p, 3, 0, revision)
          == GDC_OK);
    ++revision;

    CHECK(gdc_resolve(d, address, revision, &loc)
          == GDC_OK);

    CHECK(loc.region == 3 && loc.offset == 0);

    for (uint32_t i = 0; i < pages; ++i) {
        CHECK(gdc_remove(d, i, revision) == GDC_OK);
        ++revision;
    }

    CHECK(gdc_inspect(d, &st) == GDC_OK);
    CHECK(st.resident_pages == 0);
    CHECK(st.allocated_leaves == 0);
    CHECK(st.metadata_bytes == empty_bytes);

    /*
     * Fragmented occupancy: touch one page per leaf.
     * Unlike the sequential fill, this exercises
     * worst-case directory fragmentation.
     */
    for (uint32_t i = 0; i < pages; i += 256u) {
        CHECK(gdc_publish(d, i, 4, 0, revision)
              == GDC_OK);
        ++revision;
    }

    CHECK(gdc_inspect(d, &st) == GDC_OK);
    CHECK(st.metadata_bytes <= GDC_DIRECTORY_LIMIT);

    printf("FRAGMENTED PAGE=%u RESIDENT=%u "
           "LEAVES=%u METADATA=%zu\n",
           page_bytes, st.resident_pages,
           st.allocated_leaves, st.metadata_bytes);

    for (uint32_t i = 0; i < pages; i += 256u) {
        CHECK(gdc_remove(d, i, revision) == GDC_OK);
        ++revision;
    }

    CHECK(gdc_inspect(d, &st) == GDC_OK);
    CHECK(st.metadata_bytes == empty_bytes);
    CHECK(st.allocated_leaves == 0);

    printf("LIFECYCLE PAGE=%u RELOCATION=PASS "
           "STALE=PASS RECLAIM=PASS "
           "EMPTY_METADATA=%zu\n",
           page_bytes, empty_bytes);

    gdc_destroy(d);
}

int main(void)
{
    const uint32_t sizes[] = {
        64, 128, 256, 512, 1024, 4096
    };

    gdc_directory *invalid = NULL;

    CHECK(gdc_create(0, &invalid) == GDC_RANGE);
    CHECK(gdc_create(65, &invalid) == GDC_RANGE);
    CHECK(invalid == NULL);

    for (unsigned i = 0;
         i < sizeof(sizes)/sizeof(sizes[0]); ++i)
        arm(sizes[i]);

    puts("PAGE_SIZE_ARMS=6/6");
    puts("EXHAUSTIVE_BYTE_RESOLUTIONS=60000000");
    puts("GDC_QUALIFICATION=PASS");

    return 0;
}
