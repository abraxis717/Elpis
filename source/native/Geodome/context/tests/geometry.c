/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_context_geometry.h>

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

static void canonical_geometry(gd_index *g)
{
    uint32_t occupied = 0;
    uint32_t unoccupied = 0;

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t code, recovered;

        CHECK(gd_vertex_code(g, v, &code) == GD_OK);
        CHECK(gd_resolve_code(g, code, &recovered)
              == GD_OK);

        CHECK(recovered == v);
    }

    for (uint32_t code = 0; code < GD_CAPACITY; ++code) {
        uint32_t v;
        gd_status rc = gd_resolve_code(g, code, &v);

        if (rc == GD_OK) {
            uint32_t recovered;

            CHECK(gd_vertex_code(g, v, &recovered)
                  == GD_OK);

            CHECK(recovered == code);

            ++occupied;

        } else {
            CHECK(rc == GD_UNOCCUPIED);

            gdc_geometric_address address = {code, 0};
            uint32_t logical = UINT32_MAX;

            CHECK(gdc_geometry_decode(
                g, &address, &logical)
                == GD_UNOCCUPIED);

            CHECK(logical == UINT32_MAX);

            ++unoccupied;
        }
    }

    CHECK(occupied == GD_VERTICES);
    CHECK(occupied + unoccupied == GD_CAPACITY);

    printf("CANONICAL_CODES OCCUPIED=%u "
           "UNOCCUPIED=%u BIJECTION=PASS\n",
           occupied, unoccupied);
}

static void exhaustive_geometry(gd_index *g)
{
    uint64_t start = now_ns();

    for (uint32_t a = 0; a < GDC_CAPACITY; ++a) {
        gdc_geometric_address address;
        uint32_t recovered;

        CHECK(gdc_geometry_encode(g, a, &address)
              == GD_OK);

        CHECK(gdc_geometry_decode(
            g, &address, &recovered) == GD_OK);

        CHECK(recovered == a);
    }

    uint64_t elapsed = now_ns() - start;

    printf("GEOMETRIC_ROUNDTRIP BYTES=%u "
           "ELAPSED_NS=%" PRIu64 " PASS\n",
           GDC_CAPACITY, elapsed);

    /*
     * Boundary and invalid ordinal checks.
     */
    gdc_geometric_address address;
    uint32_t recovered = UINT32_MAX;

    CHECK(gdc_geometry_encode(
        g, GDC_CAPACITY, &address) == GD_RANGE);

    CHECK(gdc_geometry_encode(
        g, GDC_CAPACITY - 1u, &address) == GD_OK);

    ++address.ordinal;

    CHECK(gdc_geometry_decode(
        g, &address, &recovered) == GD_RANGE);

    CHECK(recovered == UINT32_MAX);

    address.ordinal = UINT32_MAX;

    CHECK(gdc_geometry_decode(
        g, &address, &recovered) == GD_RANGE);

    CHECK(recovered == UINT32_MAX);

    puts("GEOMETRIC_BOUNDARY_REFUSAL=PASS");
}

static void residency_arm(gd_index *g, uint32_t size)
{
    gdc_directory *d = NULL;
    gdc_stats s;

    CHECK(gdc_create(size, &d) == GDC_OK);
    CHECK(gdc_inspect(d, &s) == GDC_OK);

    gdc_change *changes =
        calloc(GDC_BATCH_MAX, sizeof(*changes));

    CHECK(changes != NULL);

    for (uint32_t p = 0; p < s.logical_pages;) {
        uint32_t n = s.logical_pages - p;

        if (n > GDC_BATCH_MAX)
            n = GDC_BATCH_MAX;

        for (uint32_t i = 0; i < n; ++i) {
            changes[i].page = p + i;
            changes[i].region = 1;
            changes[i].offset =
                (uint64_t)(p + i) * size;
        }

        CHECK(gdc_inspect(d, &s) == GDC_OK);

        CHECK(gdc_apply(d, changes, n, s.revision)
              == GDC_OK);

        p += n;
    }

    uint64_t start = now_ns();

    /*
     * Every byte is resolved through geometry,
     * then through the authoritative directory.
     */
    for (uint32_t a = 0; a < GDC_CAPACITY; ++a) {
        gdc_geometric_address address;
        gdc_mapping m;

        CHECK(gdc_geometry_encode(g, a, &address)
              == GD_OK);

        CHECK(gdc_geometry_resolve(
            g, d, &address, &m) == GDC_OK);

        CHECK(m.address == a);
        CHECK(m.region == 1);
        CHECK(m.offset == a);
        CHECK(m.generation != 0);
    }

    uint64_t elapsed = now_ns() - start;

    gdc_geometric_address address, unchanged;
    gdc_mapping before, after, unrelated;

    CHECK(gdc_geometry_encode(g, 0, &address)
          == GD_OK);

    CHECK(gdc_geometry_resolve(
        g, d, &address, &before) == GDC_OK);

    CHECK(gdc_resolve_mapping(d, size, &unrelated)
          == GDC_OK);

    CHECK(gdc_inspect(d, &s) == GDC_OK);

    CHECK(gdc_publish(d, 0, 2, 100, s.revision)
          == GDC_OK);

    CHECK(gdc_geometry_encode(g, 0, &unchanged)
          == GD_OK);

    CHECK(address.code == unchanged.code);
    CHECK(address.ordinal == unchanged.ordinal);

    CHECK(gdc_validate_mapping(d, &before)
          == GDC_STALE);

    CHECK(gdc_validate_mapping(d, &unrelated)
          == GDC_OK);

    CHECK(gdc_geometry_resolve(
        g, d, &address, &after) == GDC_OK);

    CHECK(after.region == 2);
    CHECK(after.offset == 100);
    CHECK(after.generation != before.generation);

    CHECK(gdc_inspect(d, &s) == GDC_OK);

    CHECK(gdc_remove(d, 0, s.revision) == GDC_OK);

    CHECK(gdc_geometry_resolve(
        g, d, &address, &after) == GDC_ABSENT);

    CHECK(gdc_inspect(d, &s) == GDC_OK);

    CHECK(gdc_publish(d, 0, 2, 100, s.revision)
          == GDC_OK);

    CHECK(gdc_geometry_resolve(
        g, d, &address, &after) == GDC_OK);

    CHECK(gdc_validate_mapping(d, &before)
          == GDC_STALE);

    CHECK(gdc_inspect(d, &s) == GDC_OK);

    printf("GEOMETRIC_RESIDENCY PAGE=%u "
           "BYTES=%u METADATA=%zu "
           "ELAPSED_NS=%" PRIu64 " "
           "RELOCATION=PASS "
           "EVICTION_RESTORE=PASS "
           "UNRELATED_MAPPING=PASS\n",
           size, GDC_CAPACITY,
           s.metadata_bytes, elapsed);

    free(changes);
    gdc_destroy(d);
}

int main(void)
{
    gd_index *g = NULL;

    CHECK(gd_create(&g) == GD_OK);

    printf("REFERENCE_TOPOLOGY_BYTES=%zu\n",
           gd_payload_bytes(g));

    printf("GEOMETRIC_ADDRESS_BYTES=%zu\n",
           sizeof(gdc_geometric_address));

    canonical_geometry(g);
    exhaustive_geometry(g);

    const uint32_t sizes[] = {
        64, 128, 256, 512, 1024, 4096
    };

    for (unsigned i = 0; i < 6; ++i)
        residency_arm(g, sizes[i]);

    gd_destroy(g);

    puts("GEOMETRIC_ROUNDTRIP_BYTES=10000000");
    puts("GEOMETRIC_RESIDENCY_RESOLUTIONS=60000000");
    puts("GEOMETRIC_RESIDENCY_ARMS=6/6");
    puts("GDC_GEOMETRY_QUALIFICATION=PASS");

    return 0;
}
