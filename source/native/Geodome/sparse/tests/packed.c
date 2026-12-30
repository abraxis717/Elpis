/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_packed.h>
#include <elpis/sha256.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <time.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", \
                __LINE__, #x); \
        exit(1); \
    } \
} while (0)

static uint64_t now_ns(void)
{
    struct timespec t;

    CHECK(clock_gettime(CLOCK_MONOTONIC, &t) == 0);

    return (uint64_t)t.tv_sec *
           UINT64_C(1000000000) +
           (uint64_t)t.tv_nsec;
}

static void hash_pair(
    elpis_sha256_ctx *ctx,
    uint32_t a,
    uint32_t b)
{
    uint8_t bytes[8];

    for (unsigned i = 0; i < 4; ++i) {
        bytes[i] = (uint8_t)(a >> (8u*i));
        bytes[4u+i] = (uint8_t)(b >> (8u*i));
    }

    elpis_sha256_update(ctx, bytes, sizeof(bytes));
}

static void identity(
    const gd_index *reference,
    const gdp_index *packed)
{
    elpis_sha256_ctx ctx;
    uint8_t digest[32];
    char hex[65];

    elpis_sha256_init(&ctx);

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t a, b, recovered;

        CHECK(gd_vertex_code(reference, v, &a)
              == GD_OK);

        CHECK(gdp_vertex_code(packed, v, &b)
              == GD_OK);

        CHECK(a == b);

        CHECK(gdp_resolve_code(packed, b, &recovered)
              == GD_OK);

        CHECK(recovered == v);

        hash_pair(&ctx, v, b);
    }

    elpis_sha256_final(&ctx, digest);
    elpis_hex32(digest, hex);

    CHECK(strcmp(hex,
        "abe96202b554608bd8f5e702b70459daa"
        "af4ab33eb7dfd058723fd4d1724f51b") == 0);

    printf("CANONICAL_IDENTITY_SHA256=%s\n", hex);
    printf("VERTEX_PARITY=%u/%u\n",
           GD_VERTICES, GD_VERTICES);

    uint32_t occupied = 0;
    uint32_t absent = 0;

    for (uint32_t c = 0; c < GD_CAPACITY; ++c) {
        uint32_t a = UINT32_MAX;
        uint32_t b = UINT32_MAX;

        gd_status ra =
            gd_resolve_code(reference, c, &a);

        gd_status rb =
            gdp_resolve_code(packed, c, &b);

        CHECK(ra == rb);

        if (ra == GD_OK) {
            CHECK(a == b);
            ++occupied;
        } else {
            CHECK(ra == GD_UNOCCUPIED);
            CHECK(b == UINT32_MAX);
            ++absent;
        }
    }

    CHECK(occupied == GD_VERTICES);

    printf("CODE_PARITY=%u/%u OCCUPIED=%u "
           "ABSENT=%u\n",
           GD_CAPACITY, GD_CAPACITY,
           occupied, absent);
}

static void prefixes(
    const gd_index *reference,
    const gdp_index *packed)
{
    uint32_t a[GD_PAGE_MAX];
    uint32_t b[GD_PAGE_MAX];

    uint32_t capacity = 1;
    uint64_t prefix_cases = 0;
    uint64_t vertex_entries = 0;

    for (uint32_t d = 0; d <= GD_DEPTH; ++d) {
        uint64_t entries = 0;

        for (uint32_t c = 0; c < capacity; ++c) {
            uint32_t na, nb;

            CHECK(gd_prefix_count(
                reference, d, c, &na) == GD_OK);

            CHECK(gdp_prefix_count(
                packed, d, c, &nb) == GD_OK);

            CHECK(na == nb);

            ++prefix_cases;

            /*
             * Includes empty prefixes and complete
             * pagination of every occupied prefix.
             */
            uint32_t off = 0;

            do {
                uint32_t ka, kb;

                CHECK(gd_prefix_page(
                    reference, d, c, off,
                    GD_PAGE_MAX, a, &ka) == GD_OK);

                CHECK(gdp_prefix_page(
                    packed, d, c, off,
                    GD_PAGE_MAX, b, &kb) == GD_OK);

                CHECK(ka == kb);

                CHECK(memcmp(a, b,
                    ka * sizeof(*a)) == 0);

                off += ka;
                entries += ka;

            } while (off < na);
        }

        CHECK(entries == GD_VERTICES);

        vertex_entries += entries;

        printf("PREFIX_DEPTH=%u PREFIXES=%u "
               "VERTEX_ENTRIES=%" PRIu64 " PASS\n",
               d, capacity, entries);

        capacity *= 7u;
    }

    printf("PREFIX_CASES=%" PRIu64 "\n",
           prefix_cases);

    printf("PREFIX_VERTEX_ENTRIES=%" PRIu64 "\n",
           vertex_entries);
}

static void invalid_inputs(const gdp_index *g)
{
    uint32_t out = UINT32_MAX;
    uint32_t n = UINT32_MAX;

    CHECK(gdp_vertex_code(g, GD_VERTICES, &out)
          == GD_RANGE);

    CHECK(gdp_resolve_code(g, GD_CAPACITY, &out)
          == GD_RANGE);

    CHECK(gdp_prefix_count(g, 8, 0, &n)
          == GD_RANGE);

    CHECK(gdp_prefix_count(g, 0, 1, &n)
          == GD_RANGE);

    CHECK(gdp_prefix_page(
        g, 0, 0, 0, 0, &out, &n) == GD_RANGE);

    CHECK(gdp_prefix_page(
        g, 0, 0, GD_VERTICES + 1u,
        1, &out, &n) == GD_RANGE);

    CHECK(out == UINT32_MAX);
    CHECK(n == UINT32_MAX);

    puts("INVALID_INPUT_REFUSAL=PASS");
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

static int compare64(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a;
    uint64_t y = *(const uint64_t *)b;

    return (x > y) - (x < y);
}

static void benchmark(
    const gd_index *reference,
    const gdp_index *packed)
{
    enum { BATCH = 1024, RUNS = 1001 };

    uint64_t samples[RUNS];
    uint32_t vertices[BATCH];

    volatile uint64_t checksum = 0;

    for (unsigned mode = 0; mode < 2; ++mode) {
        uint32_t seed = 40001;

        for (unsigned r = 0; r < RUNS; ++r) {
            for (unsigned i = 0; i < BATCH; ++i)
                vertices[i] =
                    random32(&seed) % GD_VERTICES;

            uint64_t start = now_ns();

            for (unsigned i = 0; i < BATCH; ++i) {
                uint32_t code, vertex;

                if (mode == 0) {
                    CHECK(gd_vertex_code(
                        reference, vertices[i], &code)
                        == GD_OK);

                    CHECK(gd_resolve_code(
                        reference, code, &vertex)
                        == GD_OK);
                } else {
                    CHECK(gdp_vertex_code(
                        packed, vertices[i], &code)
                        == GD_OK);

                    CHECK(gdp_resolve_code(
                        packed, code, &vertex)
                        == GD_OK);
                }

                CHECK(vertex == vertices[i]);

                checksum += vertex;
            }

            samples[r] = now_ns() - start;
        }

        qsort(samples, RUNS,
              sizeof(samples[0]), compare64);

        printf("ROUNDTRIP_BATCH_NS MODE=%s "
               "P50=%.3f P95=%.3f P99=%.3f\n",
               mode ? "PACKED" : "REFERENCE",
               (double)samples[500] / BATCH,
               (double)samples[950] / BATCH,
               (double)samples[990] / BATCH);
    }

    printf("BENCHMARK_CHECKSUM=%" PRIu64 "\n",
           (uint64_t)checksum);
}

int main(void)
{
    gd_index *reference = NULL;
    gdp_index *packed = NULL;

    CHECK(gd_create(&reference) == GD_OK);

    uint64_t start = now_ns();

    CHECK(gdp_create(reference, &packed) == GD_OK);

    printf("PACKED_IMPORT_NS=%" PRIu64 "\n",
           now_ns() - start);

    size_t old_arrays =
        (2u * GD_VERTICES + GD_CAPACITY)
        * sizeof(uint32_t);

    size_t bytes = gdp_payload_bytes(packed);

    CHECK(bytes == 2u * GDP_ARRAY_BYTES);
    CHECK(bytes <= 1048576u);

    printf("REFERENCE_TOPOLOGY_BYTES=%zu\n",
           gd_payload_bytes(reference));

    printf("REFERENCE_ADDRESS_ARRAY_BYTES=%zu\n",
           old_arrays);

    printf("PACKED_ADDRESS_INDEX_BYTES=%zu\n",
           bytes);

    printf("ADDRESS_ARRAY_BYTES_SAVED=%zu\n",
           old_arrays - bytes);

    identity(reference, packed);
    prefixes(reference, packed);
    invalid_inputs(packed);
    benchmark(reference, packed);

    /*
     * Candidate must remain fully functional after
     * destruction of the dense reference topology.
     */
    gd_destroy(reference);
    reference = NULL;

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t code, recovered;

        CHECK(gdp_vertex_code(packed, v, &code)
              == GD_OK);

        CHECK(gdp_resolve_code(packed, code, &recovered)
              == GD_OK);

        CHECK(recovered == v);
    }

    puts("REFERENCE_LIFETIME_INDEPENDENCE=PASS");

    gdp_destroy(packed);

    puts("GDP_QUALIFICATION=PASS");

    return 0;
}
