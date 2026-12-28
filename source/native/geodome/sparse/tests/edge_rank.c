/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_edge_rank.h>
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

/*
 * Independent rank oracle:
 * enumerate canonical sorted neighbor lists.
 *
 * No edge-rank implementation is used to
 * determine the expected sequential edge ID.
 */
static void exhaustive(const gde_index *g)
{
    uint32_t expected=0;
    uint64_t arc_checks=0;

    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    for (uint32_t u=0;u<GD_VERTICES;++u) {
        uint32_t neighbors[6],n;

        CHECK(gdq_neighbors(
            u,neighbors,&n)==GD_OK);

        for (uint32_t i=0;i<n;++i) {
            uint32_t v=neighbors[i];

            if (v<=u)
                continue;

            uint32_t edge,reverse,lo,hi;

            CHECK(gde_edge_id(
                g,u,v,&edge)==GD_OK);

            CHECK(gde_edge_id(
                g,v,u,&reverse)==GD_OK);

            CHECK(edge==expected);
            CHECK(reverse==expected);

            CHECK(gde_edge_endpoints(
                g,edge,&lo,&hi)==GD_OK);

            CHECK(lo==u && hi==v);

            uint32_t a,b,s,d;

            CHECK(gde_arc_id(
                g,u,v,&a)==GD_OK);

            CHECK(gde_arc_id(
                g,v,u,&b)==GD_OK);

            CHECK(a==2u*expected);
            CHECK(b==2u*expected+1u);
            CHECK((a^1u)==b);

            CHECK(gde_arc_endpoints(
                g,a,&s,&d)==GD_OK);

            CHECK(s==u && d==v);

            CHECK(gde_arc_endpoints(
                g,b,&s,&d)==GD_OK);

            CHECK(s==v && d==u);

            hash_u32(&hash,lo);
            hash_u32(&hash,hi);

            ++expected;
            arc_checks+=2u;
        }
    }

    CHECK(expected==GD_EDGES);
    CHECK(arc_checks==GD_ARCS);

    uint8_t bytes[32];
    char hex[65];

    elpis_sha256_final(&hash,bytes);
    elpis_hex32(bytes,hex);

    CHECK(strcmp(hex,
        "712a8fc3d94685aeb614456ba8c88f6d"
        "f7e6c6ea8a4c19e86d4d3865ad014231")==0);

    printf("CANONICAL_EDGE_SHA256=%s\n",hex);

    printf("EDGE_RANK_PARITY=%u/%u\n",
           expected,GD_EDGES);

    printf("ARC_IDENTITY_PARITY=%" PRIu64 "/%u\n",
           arc_checks,GD_ARCS);

    puts("EDGE_ENDPOINT_ROUNDTRIP=PASS");
    puts("ARC_ENDPOINT_ROUNDTRIP=PASS");
    puts("REVERSE_ARC_XOR_IDENTITY=PASS");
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

static void invalid_inputs(const gde_index *g)
{
    uint32_t a=UINT32_MAX,b=UINT32_MAX;

    CHECK(gde_create(NULL)==GD_RANGE);

    CHECK(gde_edge_id(
        g,GD_VERTICES,0,&a)==GD_RANGE);

    CHECK(gde_edge_id(
        g,0,GD_VERTICES,&a)==GD_RANGE);

    CHECK(gde_edge_id(
        g,0,0,&a)==GD_RANGE);

    CHECK(gde_edge_id(
        NULL,0,1,&a)==GD_RANGE);

    CHECK(gde_edge_id(
        g,0,1,NULL)==GD_RANGE);

    CHECK(gde_edge_endpoints(
        g,GD_EDGES,&a,&b)==GD_RANGE);

    CHECK(gde_edge_endpoints(
        g,0,&a,&a)==GD_RANGE);

    CHECK(gde_arc_endpoints(
        g,GD_ARCS,&a,&b)==GD_RANGE);

    CHECK(gde_arc_endpoints(
        g,0,&a,&a)==GD_RANGE);

    CHECK(gde_arc_id(
        g,0,0,&a)==GD_RANGE);

    CHECK(a==UINT32_MAX && b==UINT32_MAX);

    uint32_t seed=40001;
    uint32_t rejected=0;

    for (uint32_t i=0;i<100000u;++i) {
        uint32_t u=random32(&seed)%GD_VERTICES;
        uint32_t v=random32(&seed)%GD_VERTICES;

        if (u==v)
            continue;

        uint32_t neighbors[6],n;
        unsigned found=0;

        CHECK(gdq_neighbors(
            u,neighbors,&n)==GD_OK);

        for (uint32_t j=0;j<n;++j)
            found+=(neighbors[j]==v);

        if (found)
            continue;

        a=UINT32_MAX;

        CHECK(gde_edge_id(
            g,u,v,&a)==GD_UNOCCUPIED);

        CHECK(a==UINT32_MAX);

        CHECK(gde_arc_id(
            g,u,v,&a)==GD_UNOCCUPIED);

        CHECK(a==UINT32_MAX);

        ++rejected;
    }

    printf("NONEDGE_REFUSALS=%u\n",rejected);

    puts("INVALID_INPUT_CONSERVATION=PASS");
}

static int compare64(const void *a,const void *b)
{
    uint64_t x=*(const uint64_t *)a;
    uint64_t y=*(const uint64_t *)b;

    return (x>y)-(x<y);
}

static void benchmark(const gde_index *g)
{
    enum { RUNS=1001,BATCH=1024 };

    uint64_t samples[RUNS];

    uint32_t arcs[BATCH];
    uint32_t sources[BATCH];
    uint32_t destinations[BATCH];

    volatile uint64_t checksum=0;

    for (unsigned mode=0;mode<3;++mode) {
        uint32_t seed=40001;

        for (unsigned r=0;r<RUNS;++r) {
            for (unsigned i=0;i<BATCH;++i) {
                arcs[i]=random32(&seed)%GD_ARCS;

                CHECK(gde_arc_endpoints(
                    g,arcs[i],
                    &sources[i],
                    &destinations[i])==GD_OK);
            }

            uint64_t start=now_ns();

            for (unsigned i=0;i<BATCH;++i) {
                uint32_t a,b,c;

                if (mode==0) {
                    CHECK(gde_arc_id(
                        g,sources[i],
                        destinations[i],&a)==GD_OK);

                    checksum+=a;

                } else if (mode==1) {
                    CHECK(gde_arc_endpoints(
                        g,arcs[i],&a,&b)==GD_OK);

                    checksum+=a+b;

                } else {
                    CHECK(gde_arc_endpoints(
                        g,arcs[i],&a,&b)==GD_OK);

                    CHECK(gde_arc_id(
                        g,a,b,&c)==GD_OK);

                    CHECK(c==arcs[i]);

                    checksum+=c;
                }
            }

            samples[r]=now_ns()-start;
        }

        qsort(samples,RUNS,
              sizeof(samples[0]),compare64);

        printf("EDGE_BENCH MODE=%s "
               "P50_NS=%.3f P95_NS=%.3f "
               "P99_NS=%.3f\n",
               mode==0 ? "ARC_ID" :
               mode==1 ? "ARC_ENDPOINTS" :
                         "ARC_ROUNDTRIP",
               (double)samples[500]/BATCH,
               (double)samples[950]/BATCH,
               (double)samples[990]/BATCH);
    }

    printf("BENCHMARK_CHECKSUM=%" PRIu64 "\n",
           (uint64_t)checksum);
}

int main(void)
{
    gde_index *g=NULL;

    uint64_t start=now_ns();

    CHECK(gde_create(&g)==GD_OK);

    printf("CONSTRUCTION_NS=%" PRIu64 "\n",
           now_ns()-start);

    printf("PACKED_COUNT_BYTES=%u\n",
           GDE_COUNT_BYTES);

    printf("CHECKPOINT_BYTES=%zu\n",
           GDE_CHECKPOINTS*sizeof(uint32_t));

    printf("EDGE_INDEX_BYTES=%zu\n",
           gde_payload_bytes(g));

    CHECK(gde_payload_bytes(g)<=73000u);

    exhaustive(g);
    invalid_inputs(g);
    benchmark(g);

    size_t topology=648010u+
                    gdq_static_bytes()+
                    gde_payload_bytes(g);

    CHECK(topology<=1048576u);

    printf("COMBINED_TOPOLOGY_PAYLOAD=%zu\n",
           topology);

    printf("TOPOLOGY_BUDGET_REMAINING=%zu\n",
           1048576u-topology);

    gde_destroy(g);

    puts("GDE_QUALIFICATION=PASS");

    return 0;
}
