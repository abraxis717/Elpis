#include "elpis/furyan_geometry.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;

static void check(int ok,const char *name)
{
    ++checks;

    if (!ok) {
        fprintf(stderr,
            "FAIL=%s CHECK=%lu\n",name,checks);
        exit(1);
    }
}

static double dot(
    const double a[3],
    const double b[3]
)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

/*
 * Independent orientation predicate:
 * sign of the scalar triple product of the
 * anchor and consecutive neighbor vectors.
 */
static double orientation(
    const double a[3],
    const double b[3],
    const double c[3]
)
{
    return a[0]*(b[1]*c[2]-b[2]*c[1]) +
           a[1]*(b[2]*c[0]-b[0]*c[2]) +
           a[2]*(b[0]*c[1]-b[1]*c[0]);
}

static void ports(const gd_index *g)
{
    gm_physical_port all[GM_PORT_COUNT];
    unsigned index;
    unsigned i;
    unsigned j;

    double min_cos = 1.0;
    double max_cos = -1.0;

    for (index = 0; index < GM_PORT_COUNT; ++index) {
        gm_port_key key;
        gm_physical_port inverse;

        uint32_t encoded;
        uint32_t source;
        uint32_t destination;
        uint32_t degree;
        uint32_t reverse_source;
        uint32_t reverse_destination;

        check(gm_port_decode(index,&key) == GM_OK,
              "decode");

        check(gm_port_encode(key,&encoded) == GM_OK &&
              encoded == index,
              "index roundtrip");

        check(gm_port_resolve(g,key,&all[index]) == GM_OK,
              "resolve");

        check(gm_port_from_arc(
                  g,all[index].arc,&inverse) == GM_OK,
              "arc inverse");

        check(inverse.key.axis == key.axis &&
              inverse.key.polarity == key.polarity &&
              inverse.key.port == key.port,
              "arc roundtrip");

        check(gd_degree(
                  g,all[index].anchor,&degree) == GD_OK &&
              degree == 5u,
              "exceptional degree");

        check(gd_arc_endpoints(
                  g,all[index].arc,
                  &source,&destination) == GD_OK,
              "arc endpoints");

        check(source == all[index].anchor &&
              destination == all[index].neighbor,
              "physical endpoint identity");

        check(gd_arc_endpoints(
                  g,all[index].arc^1u,
                  &reverse_source,
                  &reverse_destination) == GD_OK &&
              reverse_source == destination &&
              reverse_destination == source,
              "reverse arc identity");

        printf(
            "PORT=%u AXIS=%u POLARITY=%u LOCAL=%u "
            "ANCHOR=%u NEIGHBOR=%u ARC=%u\n",
            index,key.axis,key.polarity,key.port,
            all[index].anchor,all[index].neighbor,
            all[index].arc
        );
    }

    for (i = 0; i < GM_PORT_COUNT; ++i)
        for (j = i+1u; j < GM_PORT_COUNT; ++j)
            check(all[i].arc != all[j].arc,
                  "unique directed port");

    for (i = 0; i < GM_PORT_COUNT; i += 5u) {
        double a[3];

        check(gd_xyz(g,all[i].anchor,a) == GD_OK,
              "anchor coordinates");

        for (j = 0; j < 5u; ++j) {
            double b[3];
            double c[3];
            double u[3];
            double v[3];

            double bb;
            double cc;
            double cosine;

            unsigned k;

            check(all[i].arc <= all[i+j].arc,
                  "minimum arc phase");

            check(gd_xyz(
                      g,all[i+j].neighbor,b) == GD_OK,
                  "neighbor coordinates");

            check(gd_xyz(
                      g,all[i+(j+1u)%5u].neighbor,c)
                  == GD_OK,
                  "next neighbor coordinates");

            check(orientation(a,b,c) > 0.0,
                  "outward cyclic orientation");

            bb = dot(a,b)/dot(a,a);
            cc = dot(a,c)/dot(a,a);

            for (k = 0; k < 3u; ++k) {
                u[k] = b[k]-bb*a[k];
                v[k] = c[k]-cc*a[k];
            }

            cosine = dot(u,v) /
                sqrt(dot(u,u)*dot(v,v));

            check(isfinite(cosine),
                  "finite tangent angle");

            if (cosine < min_cos)
                min_cos = cosine;

            if (cosine > max_cos)
                max_cos = cosine;
        }
    }

    printf("TANGENT_GAP_COS_MIN=%.9f\n",min_cos);
    printf("TANGENT_GAP_COS_MAX=%.9f\n",max_cos);

    puts("ALL_PORT_ROUNDTRIPS=PASS");
    puts("UNIQUE_PHYSICAL_ARCS=60");
    puts("OUTWARD_CYCLIC_ORIENTATION=PASS");
}

static void binding(const gd_index *g)
{
    fl_problem p = {0};
    fl_port_binding b = {0};
    fl_certificate c;
    fl_statistics s;

    fl_physical_operation op;
    fl_physical_operation before;

    unsigned i;

    p.abi = FL_ABI_VERSION;
    p.operation_count = FL_MAX_OPERATIONS;

    b.abi = FL_GEOMETRY_ABI;
    b.operation_count = FL_MAX_OPERATIONS;

    for (i = 0; i < FL_MAX_OPERATIONS; ++i)
        b.port_index[i] = (uint8_t)i;

    p.edge_count = 2u;
    p.edges[0] = (fl_edge){FL_ROUTE,0u,1u};
    p.edges[1] = (fl_edge){FL_MEMORY,1u,2u};

    check(fl_resolve(
              &p,UINT64_C(1000000),&c,&s) == FL_OK,
          "abstract certificate");

    check(fl_binding_validate(g,&p,&b) == FL_OK,
          "full physical binding");

    for (i = 0; i < FL_MAX_OPERATIONS; ++i) {
        uint32_t index;

        check(fl_bound_operation(
                  g,&p,&b,&c,i,&op) == FL_OK,
              "bound operation");

        check(op.operation == i &&
              op.rank == c.ranks[i],
              "rank conservation");

        check(gm_port_encode(
                  op.port.key,&index) == GM_OK &&
              index == b.port_index[i],
              "physical identity conservation");
    }

    memset(&op,0xA5,sizeof(op));
    memcpy(&before,&op,sizeof(op));

    b.port_index[59] = b.port_index[0];

    check(fl_bound_operation(
              g,&p,&b,&c,0u,&op) == FL_INVALID,
          "duplicate port refusal");

    check(memcmp(&op,&before,sizeof(op)) == 0,
          "duplicate output conservation");

    b.port_index[59] = 60u;

    check(fl_binding_validate(g,&p,&b) == FL_INVALID,
          "invalid port refusal");

    b.port_index[59] = 59u;

    c.ranks[1] = c.ranks[0];

    check(fl_bound_operation(
              g,&p,&b,&c,0u,&op) == FL_BAD_WITNESS,
          "invalid certificate refusal");

    check(memcmp(&op,&before,sizeof(op)) == 0,
          "certificate output conservation");

    puts("FULL_60_OPERATION_BINDING=PASS");
    puts("DUPLICATE_PORT_REFUSAL=PASS");
    puts("INVALID_CERTIFICATE_REFUSAL=PASS");
    puts("BOUND_OUTPUT_CONSERVATION=PASS");

    printf("PORT_BINDING_BYTES=%zu\n",sizeof(b));
    printf("PHYSICAL_OPERATION_BYTES=%zu\n",sizeof(op));
}

static void invalid(const gd_index *g)
{
    gm_physical_port port;
    gm_physical_port before;
    gm_port_key key = {0u,0u,5u};
    uint32_t index = UINT32_MAX;

    memset(&port,0xA5,sizeof(port));
    memcpy(&before,&port,sizeof(port));

    check(gm_port_encode(key,&index) == GM_INVALID &&
          index == UINT32_MAX,
          "invalid local port");

    check(gm_port_resolve(g,key,&port) == GM_INVALID,
          "invalid port resolution");

    check(gm_port_from_arc(g,GD_ARCS,&port) == GM_INVALID,
          "invalid arc");

    check(memcmp(&port,&before,sizeof(port)) == 0,
          "invalid output conservation");

    puts("PORT_DOMAIN_REFUSAL=PASS");
}

int main(void)
{
    gd_index *g = NULL;

    check(gd_create(&g) == GD_OK && g != NULL,
          "canonical geometry construction");

    printf("GEODOME_PAYLOAD_BYTES=%zu\n",
           gd_payload_bytes(g));

    ports(g);
    binding(g);
    invalid(g);

    gd_destroy(g);

    printf("GEOMETRY_CHECKS=%lu\n",checks);
    puts("FURYAN_GEOMETRIC_BINDING=PASS");

    return 0;
}
