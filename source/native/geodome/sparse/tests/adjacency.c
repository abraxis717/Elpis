/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_procedural.h>
#include <elpis/sha256.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <time.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr,"FAIL line=%d: %s\n", \
                __LINE__,#x); \
        exit(1); \
    } \
} while (0)

static uint64_t now_ns(void)
{
    struct timespec t;

    CHECK(clock_gettime(CLOCK_MONOTONIC,&t)==0);

    return (uint64_t)t.tv_sec *
           UINT64_C(1000000000) +
           (uint64_t)t.tv_nsec;
}

static void hash_u32(
    elpis_sha256_ctx *ctx,uint32_t x)
{
    uint8_t bytes[4];

    for (unsigned i=0;i<4;++i)
        bytes[i]=(uint8_t)(x>>(8u*i));

    elpis_sha256_update(ctx,bytes,sizeof(bytes));
}

static void exhaustive(const gd_index *g)
{
    uint64_t arcs=0, edges=0;
    uint32_t degree5=0,degree6=0;

    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    for (uint32_t v=0;v<GD_VERTICES;++v) {
        uint32_t a[6],b[6],na,nb,d;

        CHECK(gd_neighbors(g,v,a,&na)==GD_OK);
        CHECK(gdq_neighbors(v,b,&nb)==GD_OK);
        CHECK(gdq_degree(v,&d)==GD_OK);

        if (na!=nb || d!=nb ||
            memcmp(a,b,na*sizeof(*a))!=0) {

            fprintf(stderr,
                "ADJACENCY_MISMATCH VERTEX=%u "
                "REFERENCE_COUNT=%u "
                "PROCEDURAL_COUNT=%u\n",
                v,na,nb);

            exit(1);
        }

        if (d==5u)
            ++degree5;
        else {
            CHECK(d==6u);
            ++degree6;
        }

        arcs+=nb;

        for (uint32_t i=0;i<nb;++i) {
            CHECK(b[i]<GD_VERTICES);
            CHECK(b[i]!=v);

            if (i)
                CHECK(b[i-1u]<b[i]);

            if (v<b[i]) {
                hash_u32(&hash,v);
                hash_u32(&hash,b[i]);

                ++edges;
            }

            uint32_t reverse[6],nr;
            unsigned found=0;

            CHECK(gdq_neighbors(
                b[i],reverse,&nr)==GD_OK);

            for (uint32_t j=0;j<nr;++j)
                found+=(reverse[j]==v);

            CHECK(found==1u);
        }
    }

    CHECK(degree5==12u);
    CHECK(degree6==GD_VERTICES-12u);
    CHECK(arcs==GD_ARCS);
    CHECK(edges==GD_EDGES);

    uint8_t digest[32];
    char hex[65];

    elpis_sha256_final(&hash,digest);
    elpis_hex32(digest,hex);

    CHECK(strcmp(hex,
        "712a8fc3d94685aeb614456ba8c88f6d"
        "f7e6c6ea8a4c19e86d4d3865ad014231")==0);

    printf("CANONICAL_EDGE_SHA256=%s\n",hex);

    printf("ADJACENCY_PARITY=%u/%u\n",
           GD_VERTICES,GD_VERTICES);

    printf("DEGREE5=%u DEGREE6=%u\n",
           degree5,degree6);

    printf("DIRECTED_ARCS=%" PRIu64 "\n",arcs);
    printf("UNDIRECTED_EDGES=%" PRIu64 "\n",edges);

    puts("RECIPROCAL_ADJACENCY=PASS");
    puts("CANONICAL_NEIGHBOR_ORDER=PASS");
}

static void invalid_inputs(void)
{
    uint32_t out[6]={1,2,3,4,5,6};
    uint32_t n=UINT32_MAX;

    CHECK(gdq_neighbors(
        GD_VERTICES,out,&n)==GD_RANGE);

    CHECK(gdq_neighbors(
        UINT32_MAX,out,&n)==GD_RANGE);

    CHECK(gdq_neighbors(0,NULL,&n)==GD_RANGE);
    CHECK(gdq_neighbors(0,out,NULL)==GD_RANGE);

    CHECK(gdq_degree(
        GD_VERTICES,&n)==GD_RANGE);

    CHECK(gdq_degree(0,NULL)==GD_RANGE);

    CHECK(n==UINT32_MAX);

    for (unsigned i=0;i<6;++i)
        CHECK(out[i]==i+1u);

    puts("INVALID_INPUT_CONSERVATION=PASS");
}

static uint32_t random32(uint32_t *s)
{
    uint32_t x=*s;

    x^=x<<13;
    x^=x>>17;
    x^=x<<5;

    *s=x;

    return x;
}

static int compare64(const void *a,const void *b)
{
    uint64_t x=*(const uint64_t *)a;
    uint64_t y=*(const uint64_t *)b;

    return (x>y)-(x<y);
}

static void benchmark(const gd_index *g)
{
    enum { RUNS=1001,BATCH=1024 };

    uint64_t samples[RUNS];
    uint32_t ids[BATCH];

    volatile uint64_t checksum=0;

    /*
     * Distinguish interior and boundary costs.
     * Uniform random sampling alone would hide
     * the relatively rare boundary cases.
     */
    for (unsigned group=0;group<4;++group) {
        for (unsigned mode=0;mode<2;++mode) {
            uint32_t seed=40001;

            for (unsigned r=0;r<RUNS;++r) {
                for (unsigned i=0;i<BATCH;++i) {
                    uint32_t x=random32(&seed);

                    if (group==0)
                        ids[i]=x%GD_VERTICES;
                    else if (group==1)
                        ids[i]=3582u+
                            x%(GD_VERTICES-3582u);
                    else if (group==2)
                        ids[i]=12u+x%3570u;
                    else
                        ids[i]=x%12u;
                }

                uint64_t start=now_ns();

                for (unsigned i=0;i<BATCH;++i) {
                    uint32_t out[6],n;

                    gd_status rc=mode==0 ?
                        gd_neighbors(g,ids[i],out,&n) :
                        gdq_neighbors(ids[i],out,&n);

                    CHECK(rc==GD_OK);

                    checksum+=out[0]+n;
                }

                samples[r]=now_ns()-start;
            }

            qsort(samples,RUNS,
                  sizeof(samples[0]),compare64);

            printf("ADJ_BENCH GROUP=%s MODE=%s "
                   "P50_NS=%.3f P95_NS=%.3f "
                   "P99_NS=%.3f\n",
                   group==0 ? "UNIFORM" :
                   group==1 ? "INTERIOR" :
                   group==2 ? "BASE_EDGE" :
                              "BASE_VERTEX",
                   mode ? "PROCEDURAL" : "REFERENCE",
                   (double)samples[500]/BATCH,
                   (double)samples[950]/BATCH,
                   (double)samples[990]/BATCH);
        }
    }

    printf("BENCHMARK_CHECKSUM=%" PRIu64 "\n",
           (uint64_t)checksum);
}

int main(void)
{
    gd_index *g=NULL;

    CHECK(gd_create(&g)==GD_OK);

    exhaustive(g);
    invalid_inputs();
    benchmark(g);

    gd_destroy(g);

    uint64_t arcs=0;

    for (uint32_t v=0;v<GD_VERTICES;++v) {
        uint32_t out[6],n;

        CHECK(gdq_neighbors(v,out,&n)==GD_OK);

        arcs+=n;
    }

    CHECK(arcs==GD_ARCS);

    CHECK(gdq_static_bytes()==306u);

    printf("PROCEDURAL_STATIC_BYTES=%zu\n",
           gdq_static_bytes());

    puts("REFERENCE_LIFETIME_INDEPENDENCE=PASS");
    puts("GDQ_ADJACENCY_QUALIFICATION=PASS");

    return 0;
}
