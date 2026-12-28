/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_packed.h>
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

static uint32_t random32(uint32_t *s)
{
    uint32_t x = *s;

    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;

    *s = x;

    return x;
}

static void corruption_tests(
    uint8_t *image,
    gdp_index *valid)
{
    uint32_t seed = 40001;

    unsigned passed = 0;

    /*
     * Exercise both permutations and their
     * boundary/padding bytes.
     */
    for (unsigned i = 0; i < 256; ++i) {
        size_t pos;

        if (i == 0)
            pos = 0;
        else if (i == 1)
            pos = GDP_ARRAY_BYTES - 1u;
        else if (i == 2)
            pos = GDP_ARRAY_BYTES;
        else if (i == 3)
            pos = GDP_IMAGE_BYTES - 1u;
        else
            pos = random32(&seed) % GDP_IMAGE_BYTES;

        uint8_t bit =
            (uint8_t)(1u << (random32(&seed) & 7u));

        image[pos] ^= bit;

        gdp_index *out = valid;

        CHECK(gdp_import_v1(
            image, GDP_IMAGE_BYTES, &out)
            == GD_INVARIANT);

        CHECK(out == valid);

        image[pos] ^= bit;

        ++passed;
    }

    gdp_index *out = valid;

    CHECK(gdp_import_v1(
        image, GDP_IMAGE_BYTES - 1u, &out)
        == GD_RANGE);

    CHECK(out == valid);

    CHECK(gdp_import_v1(
        image, GDP_IMAGE_BYTES + 1u, &out)
        == GD_RANGE);

    CHECK(out == valid);

    CHECK(gdp_import_v1(
        NULL, GDP_IMAGE_BYTES, &out)
        == GD_RANGE);

    CHECK(out == valid);

    CHECK(gdp_import_v1(
        image, GDP_IMAGE_BYTES, NULL)
        == GD_RANGE);

    printf("CORRUPTION_REFUSAL=%u/256\n", passed);

    puts("INVALID_IMAGE_LENGTH_REFUSAL=PASS");
    puts("FAILED_IMPORT_OUTPUT_CONSERVATION=PASS");
}

int main(int argc, char **argv)
{
    CHECK(argc == 2);

    uint8_t *image = malloc(GDP_IMAGE_BYTES);

    CHECK(image != NULL);

    FILE *f = fopen(argv[1], "rb");

    CHECK(f != NULL);

    CHECK(fread(image, 1, GDP_IMAGE_BYTES, f)
          == GDP_IMAGE_BYTES);

    CHECK(fgetc(f) == EOF);
    CHECK(!ferror(f));
    CHECK(fclose(f) == 0);

    gdp_index *g = NULL;

    uint64_t start = now_ns();

    CHECK(gdp_import_v1(
        image, GDP_IMAGE_BYTES, &g) == GD_OK);

    printf("STANDALONE_IMPORT_NS=%" PRIu64 "\n",
           now_ns() - start);

    printf("STANDALONE_INDEX_BYTES=%zu\n",
           gdp_payload_bytes(g));

    CHECK(gdp_payload_bytes(g) == GDP_IMAGE_BYTES);

    corruption_tests(image, g);

    uint8_t *exported = malloc(GDP_IMAGE_BYTES);

    CHECK(exported != NULL);

    CHECK(gdp_export_v1(
        g, exported, GDP_IMAGE_BYTES) == GD_OK);

    CHECK(memcmp(
        image, exported, GDP_IMAGE_BYTES) == 0);

    free(exported);

    puts("IMAGE_ROUNDTRIP_EXACT=PASS");

    /*
     * Destroy the input image before using the index.
     * The runtime must own its packed representation.
     */
    memset(image, 0, GDP_IMAGE_BYTES);
    free(image);

    uint32_t occupied = 0;
    uint32_t absent = 0;

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t code, recovered;

        CHECK(gdp_vertex_code(g, v, &code) == GD_OK);

        CHECK(gdp_resolve_code(g, code, &recovered)
              == GD_OK);

        CHECK(recovered == v);
    }

    for (uint32_t c = 0; c < GD_CAPACITY; ++c) {
        uint32_t v = UINT32_MAX;

        gd_status rc = gdp_resolve_code(g, c, &v);

        if (rc == GD_OK) {
            uint32_t code;

            CHECK(gdp_vertex_code(g, v, &code)
                  == GD_OK);

            CHECK(code == c);

            ++occupied;
        } else {
            CHECK(rc == GD_UNOCCUPIED);
            CHECK(v == UINT32_MAX);

            ++absent;
        }
    }

    CHECK(occupied == GD_VERTICES);
    CHECK(occupied + absent == GD_CAPACITY);

    printf("STANDALONE_VERTEX_ROUNDTRIPS=%u\n",
           GD_VERTICES);

    printf("STANDALONE_CODES=%u OCCUPIED=%u "
           "ABSENT=%u\n",
           GD_CAPACITY, occupied, absent);

    uint32_t capacity = 1;
    uint64_t cases = 0;

    for (uint32_t d = 0; d <= GD_DEPTH; ++d) {
        uint64_t total = 0;

        for (uint32_t c = 0; c < capacity; ++c) {
            uint32_t n;

            CHECK(gdp_prefix_count(g, d, c, &n)
                  == GD_OK);

            total += n;
            ++cases;
        }

        CHECK(total == GD_VERTICES);

        capacity *= 7u;
    }

    printf("STANDALONE_PREFIX_CASES=%" PRIu64 "\n",
           cases);

    puts("INPUT_IMAGE_LIFETIME_INDEPENDENCE=PASS");

    gdp_destroy(g);

    puts("GDP_STANDALONE_QUALIFICATION=PASS");

    return 0;
}
