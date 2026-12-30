/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_procedural.h>
#include <elpis/sha256.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <math.h>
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

static void hash_u32(
    elpis_sha256_ctx *ctx, uint32_t x)
{
    uint8_t bytes[4];

    for (unsigned i = 0; i < 4; ++i)
        bytes[i] = (uint8_t)(x >> (8u*i));

    elpis_sha256_update(ctx, bytes, sizeof(bytes));
}

static void hash_double(
    elpis_sha256_ctx *ctx, double x)
{
    uint64_t bits;
    uint8_t bytes[8];

    CHECK(sizeof(x) == sizeof(bits));

    memcpy(&bits, &x, sizeof(bits));

    for (unsigned i = 0; i < 8; ++i)
        bytes[i] = (uint8_t)(bits >> (8u*i));

    elpis_sha256_update(ctx, bytes, sizeof(bytes));
}

static void digest(
    const char *name, elpis_sha256_ctx *ctx)
{
    uint8_t bytes[32];
    char hex[65];

    elpis_sha256_final(ctx, bytes);
    elpis_hex32(bytes, hex);

    printf("%s=%s\n", name, hex);
}

static void vertices(const gd_index *g)
{
    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    double max_error = 0;
    uint32_t exact = 0;

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        double a[3], b[3];

        CHECK(gd_xyz(g, v, a) == GD_OK);
        CHECK(gdq_xyz(v, b) == GD_OK);

        for (unsigned t = 0; t < 3; ++t) {
            double error = fabs(a[t]-b[t]);

            if (error > max_error)
                max_error = error;

            hash_double(&hash, b[t]);
        }

        if (memcmp(a,b,sizeof(a)) != 0) {
            fprintf(stderr,
                "VERTEX_MISMATCH=%u\n"
                "REFERENCE=%a,%a,%a\n"
                "PROCEDURAL=%a,%a,%a\n",
                v,a[0],a[1],a[2],
                b[0],b[1],b[2]);

            exit(1);
        }

        ++exact;
    }

    printf("VERTEX_BIT_EXACT=%u/%u\n",
           exact, GD_VERTICES);

    printf("VERTEX_MAX_ABSOLUTE_ERROR=%.17g\n",
           max_error);

    digest("COORDINATE_SHA256", &hash);
}

static void faces(const gd_index *g)
{
    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    for (uint32_t f = 0; f < GD_FACES; ++f) {
        uint32_t a[3], b[3];

        CHECK(gd_face(g, f, a) == GD_OK);
        CHECK(gdq_face(f, b) == GD_OK);

        if (memcmp(a,b,sizeof(a)) != 0) {
            fprintf(stderr,
                "FACE_MISMATCH=%u\n"
                "REFERENCE=%u,%u,%u\n"
                "PROCEDURAL=%u,%u,%u\n",
                f,a[0],a[1],a[2],
                b[0],b[1],b[2]);

            exit(1);
        }

        CHECK(b[0] < GD_VERTICES);
        CHECK(b[1] < GD_VERTICES);
        CHECK(b[2] < GD_VERTICES);

        CHECK(b[0] != b[1]);
        CHECK(b[1] != b[2]);
        CHECK(b[0] != b[2]);

        for (unsigned t = 0; t < 3; ++t)
            hash_u32(&hash, b[t]);
    }

    printf("FACE_ORDER_PARITY=%u/%u\n",
           GD_FACES, GD_FACES);

    digest("FACE_SHA256", &hash);
}

static void invalid_inputs(void)
{
    double xyz[3] = {1,2,3};
    uint32_t f[3] = {4,5,6};

    CHECK(gdq_xyz(GD_VERTICES, xyz) == GD_RANGE);
    CHECK(gdq_xyz(UINT32_MAX, xyz) == GD_RANGE);
    CHECK(gdq_xyz(0, NULL) == GD_RANGE);

    CHECK(gdq_face(GD_FACES, f) == GD_RANGE);
    CHECK(gdq_face(UINT32_MAX, f) == GD_RANGE);
    CHECK(gdq_face(0, NULL) == GD_RANGE);

    CHECK(xyz[0]==1 && xyz[1]==2 && xyz[2]==3);
    CHECK(f[0]==4 && f[1]==5 && f[2]==6);

    puts("INVALID_INPUT_CONSERVATION=PASS");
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

    return (x>y)-(x<y);
}

static void benchmark(const gd_index *g)
{
    enum { RUNS=1001, BATCH=1024 };

    uint64_t samples[RUNS];
    uint32_t ids[BATCH];

    volatile double xyz_sink = 0;
    volatile uint64_t face_sink = 0;

    for (unsigned mode=0; mode<4; ++mode) {
        uint32_t seed = 40001;

        for (unsigned r=0; r<RUNS; ++r) {
            for (unsigned i=0; i<BATCH; ++i)
                ids[i] = random32(&seed) %
                    (mode<2 ? GD_VERTICES : GD_FACES);

            uint64_t start = now_ns();

            for (unsigned i=0; i<BATCH; ++i) {
                if (mode<2) {
                    double xyz[3];

                    gd_status rc = mode==0 ?
                        gd_xyz(g,ids[i],xyz) :
                        gdq_xyz(ids[i],xyz);

                    CHECK(rc == GD_OK);

                    xyz_sink += xyz[0];
                } else {
                    uint32_t f[3];

                    gd_status rc = mode==2 ?
                        gd_face(g,ids[i],f) :
                        gdq_face(ids[i],f);

                    CHECK(rc == GD_OK);

                    face_sink += f[0];
                }
            }

            samples[r] = now_ns()-start;
        }

        qsort(samples,RUNS,sizeof(samples[0]),compare64);

        printf("BENCHMARK MODE=%s "
               "P50_NS=%.3f P95_NS=%.3f P99_NS=%.3f\n",
               mode==0 ? "XYZ_REFERENCE" :
               mode==1 ? "XYZ_PROCEDURAL" :
               mode==2 ? "FACE_REFERENCE" :
                         "FACE_PROCEDURAL",
               (double)samples[500]/BATCH,
               (double)samples[950]/BATCH,
               (double)samples[990]/BATCH);
    }

    CHECK(isfinite(xyz_sink));
    CHECK(face_sink != 0);
}

int main(void)
{
    gd_index *g = NULL;

    CHECK(gd_create(&g) == GD_OK);

    vertices(g);
    faces(g);
    invalid_inputs();
    benchmark(g);

    gd_destroy(g);

    /*
     * No reference topology remains alive.
     */
    for (uint32_t v=0; v<GD_VERTICES; ++v) {
        double xyz[3];

        CHECK(gdq_xyz(v,xyz) == GD_OK);
    }

    for (uint32_t f=0; f<GD_FACES; ++f) {
        uint32_t vertices[3];

        CHECK(gdq_face(f,vertices) == GD_OK);
    }

    printf("PROCEDURAL_STATIC_TABLE_BYTES=%zu\n",
           gdq_static_bytes());

    CHECK(gdq_static_bytes() <= 512u);

    puts("REFERENCE_LIFETIME_INDEPENDENCE=PASS");
    puts("GDQ_QUALIFICATION=PASS");

    return 0;
}
