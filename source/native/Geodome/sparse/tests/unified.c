/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome.h>
#include <elpis/sha256.h>

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <inttypes.h>
#include <time.h>

extern int ct_index_payload_plan(size_t *);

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

    return (uint64_t)t.tv_sec*
           UINT64_C(1000000000)+
           (uint64_t)t.tv_nsec;
}

static void hash32(
    elpis_sha256_ctx *ctx,uint32_t x)
{
    uint8_t bytes[4];

    for (unsigned i=0;i<4;++i)
        bytes[i]=(uint8_t)(x>>(8u*i));

    elpis_sha256_update(ctx,bytes,sizeof(bytes));
}

static void hash64(
    elpis_sha256_ctx *ctx,uint64_t x)
{
    uint8_t bytes[8];

    for (unsigned i=0;i<8;++i)
        bytes[i]=(uint8_t)(x>>(8u*i));

    elpis_sha256_update(ctx,bytes,sizeof(bytes));
}

static void digest(
    const char *name,elpis_sha256_ctx *ctx)
{
    uint8_t bytes[32];
    char hex[65];

    elpis_sha256_final(ctx,bytes);
    elpis_hex32(bytes,hex);

    printf("%s=%s\n",name,hex);
}

static void topology(const gd_index *g)
{
    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    for (uint32_t v=0;v<GD_VERTICES;++v) {
        uint32_t code,recovered;
        uint32_t neighbors[6],n;
        double xyz[3];

        CHECK(gd_vertex_code(g,v,&code)==GD_OK);

        CHECK(gd_resolve_code(
            g,code,&recovered)==GD_OK);

        CHECK(recovered==v);

        CHECK(gd_xyz(g,v,xyz)==GD_OK);

        CHECK(gd_neighbors(
            g,v,neighbors,&n)==GD_OK);

        CHECK(n==(v<12u?5u:6u));

        hash32(&hash,v);
        hash32(&hash,code);
        hash32(&hash,n);

        for (unsigned t=0;t<3;++t) {
            uint64_t bits;

            CHECK(sizeof(bits)==sizeof(double));

            memcpy(&bits,&xyz[t],sizeof(bits));

            hash64(&hash,bits);
        }

        for (uint32_t i=0;i<n;++i)
            hash32(&hash,neighbors[i]);
    }

    digest("UNIFIED_VERTEX_SHA256",&hash);

    elpis_sha256_init(&hash);

    for (uint32_t f=0;f<GD_FACES;++f) {
        uint32_t out[3];

        CHECK(gd_face(g,f,out)==GD_OK);

        for (unsigned t=0;t<3;++t)
            hash32(&hash,out[t]);
    }

    digest("UNIFIED_FACE_SHA256",&hash);

    elpis_sha256_init(&hash);

    for (uint32_t a=0;a<GD_ARCS;++a) {
        uint32_t u,v,recovered;

        CHECK(gd_arc_endpoints(
            g,a,&u,&v)==GD_OK);

        CHECK(gd_arc_id(
            g,u,v,&recovered)==GD_OK);

        CHECK(recovered==a);

        hash32(&hash,a);
        hash32(&hash,u);
        hash32(&hash,v);
    }

    digest("UNIFIED_ARC_SHA256",&hash);

    printf("VERTICES=%u FACES=%u ARCS=%u\n",
           GD_VERTICES,GD_FACES,GD_ARCS);
}

static void addressing(const gd_index *g)
{
    elpis_sha256_ctx hash;
    elpis_sha256_init(&hash);

    uint32_t occupied=0;

    for (uint32_t c=0;c<GD_CAPACITY;++c) {
        uint32_t v=UINT32_MAX;

        gd_status rc=gd_resolve_code(g,c,&v);

        CHECK(rc==GD_OK || rc==GD_UNOCCUPIED);

        if (rc==GD_OK)
            ++occupied;
        else
            CHECK(v==UINT32_MAX);

        hash32(&hash,c);
        hash32(&hash,(uint32_t)rc);
        hash32(&hash,v);
    }

    CHECK(occupied==GD_VERTICES);

    digest("UNIFIED_CODE_SHA256",&hash);

    elpis_sha256_init(&hash);

    uint32_t capacity=1;
    uint64_t cases=0,entries=0;

    for (uint32_t depth=0;
         depth<=GD_DEPTH;++depth) {

        uint64_t total=0;

        for (uint32_t c=0;c<capacity;++c) {
            uint32_t n;

            CHECK(gd_prefix_count(
                g,depth,c,&n)==GD_OK);

            hash32(&hash,depth);
            hash32(&hash,c);
            hash32(&hash,n);

            total+=n;
            ++cases;

            for (uint32_t off=0;off<n;) {
                uint32_t out[GD_PAGE_MAX],k;

                CHECK(gd_prefix_page(
                    g,depth,c,off,GD_PAGE_MAX,
                    out,&k)==GD_OK);

                CHECK(k>0 && k<=n-off);

                for (uint32_t i=0;i<k;++i)
                    hash32(&hash,out[i]);

                entries+=k;
                off+=k;
            }

            uint32_t sentinel=UINT32_MAX,k=99;

            CHECK(gd_prefix_page(
                g,depth,c,n,1,
                &sentinel,&k)==GD_OK);

            CHECK(k==0);
            CHECK(sentinel==UINT32_MAX);
        }

        CHECK(total==GD_VERTICES);

        capacity*=7u;
    }

    digest("UNIFIED_PREFIX_SHA256",&hash);

    printf("PREFIX_CASES=%" PRIu64 "\n",cases);
    printf("PREFIX_ENTRIES=%" PRIu64 "\n",entries);
}

static void refusals(const gd_index *g)
{
    uint32_t a=UINT32_MAX,b=UINT32_MAX;

    CHECK(gd_create(NULL)==GD_RANGE);

    CHECK(gd_vertex_code(
        NULL,0,&a)==GD_RANGE);

    CHECK(gd_vertex_code(
        g,GD_VERTICES,&a)==GD_RANGE);

    CHECK(gd_resolve_code(
        g,GD_CAPACITY,&a)==GD_RANGE);

    CHECK(gd_arc_id(
        g,0,0,&a)==GD_NONEDGE);

    CHECK(gd_arc_id(
        g,GD_VERTICES,0,&a)==GD_RANGE);

    CHECK(gd_arc_endpoints(
        g,GD_ARCS,&a,&b)==GD_RANGE);

    CHECK(gd_arc_endpoints(
        g,0,&a,&a)==GD_RANGE);

    CHECK(gd_prefix_count(
        g,GD_DEPTH+1u,0,&a)==GD_RANGE);

    CHECK(gd_prefix_page(
        g,0,0,GD_VERTICES+1u,1,
        &a,&b)==GD_RANGE);

    CHECK(gd_prefix_page(
        g,0,0,0,0,&a,&b)==GD_RANGE);

    CHECK(a==UINT32_MAX && b==UINT32_MAX);

    uint32_t seed=40001;
    uint32_t rejected=0;

    for (uint32_t i=0;i<100000u;++i) {
        seed^=seed<<13;
        seed^=seed>>17;
        seed^=seed<<5;

        uint32_t u=seed%GD_VERTICES;

        seed^=seed<<13;
        seed^=seed>>17;
        seed^=seed<<5;

        uint32_t v=seed%GD_VERTICES;

        a=UINT32_MAX;

        gd_status rc=gd_arc_id(g,u,v,&a);

        if (rc==GD_NONEDGE) {
            CHECK(a==UINT32_MAX);
            ++rejected;
        } else {
            CHECK(rc==GD_OK);

            uint32_t x,y;

            CHECK(gd_arc_endpoints(
                g,a,&x,&y)==GD_OK);

            CHECK(x==u && y==v);
        }
    }

    printf("NONEDGE_REFUSALS=%u\n",rejected);

    puts("PUBLIC_API_REFUSAL_CONSERVATION=PASS");
}

int main(void)
{
    gd_index *g=NULL;

    uint64_t start=now_ns();

    CHECK(gd_create(&g)==GD_OK);

    printf("CONSTRUCTION_NS=%" PRIu64 "\n",
           now_ns()-start);

    size_t planned;

    CHECK(ct_index_payload_plan(&planned));
    CHECK(planned==gd_payload_bytes(g));

    printf("TOPOLOGY_PAYLOAD_BYTES=%zu\n",planned);

    puts("PAYLOAD_PLANNER_PARITY=PASS");

#ifdef QUALIFY_SPARSE
    CHECK(planned<=1048576u);
#endif

    topology(g);
    addressing(g);
    refusals(g);

    gd_destroy(g);

    CHECK(gd_payload_bytes(NULL)==0u);

    gd_destroy(NULL);

    puts("UNIFIED_API_QUALIFICATION=PASS");

    return 0;
}
