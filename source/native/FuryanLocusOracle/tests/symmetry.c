#include "elpis/furyan_symmetry.h"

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

static uint32_t apply(
    const gm_a5_action *a,
    uint32_t g,
    uint32_t p
)
{
    uint32_t out=UINT32_MAX;

    check(gm_a5_apply(a,g,p,&out)==GM_OK,
          "group action");

    return out;
}

static uint32_t then(
    const gm_a5_action *a,
    uint32_t p,
    uint32_t q
)
{
    uint32_t out=UINT32_MAX;

    check(gm_a5_then(a,p,q,&out)==GM_OK,
          "group composition");

    return out;
}

static void algebra(const gm_a5_action *a)
{
    uint32_t x,y,z,p;
    unsigned orders[61]={0};

    for (x=0;x<GM_A5_ORDER;++x) {
        uint32_t inverse;
        uint32_t power=0;
        unsigned order=0;

        check(apply(a,x,0u)==x,
              "reference incidence");

        check(then(a,0u,x)==x &&
              then(a,x,0u)==x,
              "two-sided identity");

        check(gm_a5_inverse(
                  a,x,&inverse)==GM_OK,
              "inverse");

        check(then(a,x,inverse)==0u &&
              then(a,inverse,x)==0u,
              "two-sided inverse");

        do {
            power=then(a,power,x);
            ++order;

            check(order<=GM_A5_ORDER,
                  "finite element order");
        } while (power!=0u);

        ++orders[order];

        for (y=0;y<GM_A5_ORDER;++y) {
            uint32_t xy=then(a,x,y);

            for (p=0;p<GM_PORT_COUNT;++p)
                check(
                    apply(a,xy,p)==
                    apply(a,y,apply(a,x,p)),
                    "composition action"
                );

            for (z=0;z<GM_A5_ORDER;++z)
                check(
                    then(a,xy,z)==
                    then(a,x,then(a,y,z)),
                    "associativity"
                );
        }
    }

    check(orders[1]==1u,"order one");
    check(orders[2]==15u,"order two");
    check(orders[3]==20u,"order three");
    check(orders[5]==24u,"order five");

    for (x=1;x<=60u;++x)
        if (x!=1u && x!=2u && x!=3u && x!=5u)
            check(orders[x]==0u,
                  "no unexpected order");

    puts("GROUP_ORDER=60");
    puts("ORDER_1_ELEMENTS=1");
    puts("ORDER_2_ELEMENTS=15");
    puts("ORDER_3_ELEMENTS=20");
    puts("ORDER_5_ELEMENTS=24");
    puts("COMPOSITION_ACTION_CASES=216000");
    puts("ASSOCIATIVITY_CASES=216000");
    puts("IDENTITY_INVERSE_CLOSURE=PASS");
}

static void regularity(const gm_a5_action *a)
{
    unsigned p,g;

    for (p=0;p<GM_PORT_COUNT;++p) {
        uint64_t seen=0;

        for (g=0;g<GM_A5_ORDER;++g) {
            uint32_t q=apply(a,g,p);
            uint64_t bit=UINT64_C(1)<<q;

            check((seen&bit)==0u,
                  "free transitive action");

            seen|=bit;
        }

        check(seen==
              ((UINT64_C(1)<<60u)-1u),
              "complete orbit");
    }

    puts("ALL_60_PORT_ORBITS=PASS");
    puts("REGULAR_ACTION=PASS");
}

static double dot(
    const double a[3],
    const double b[3]
)
{
    return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];
}

static double cosine(
    const double a[3],
    const double b[3]
)
{
    return dot(a,b)/sqrt(dot(a,a)*dot(b,b));
}

static void geometry(
    const gd_index *g,
    const gm_a5_action *a
)
{
    double xyz[12][3];
    double gram[12][12];

    unsigned r,p,q;

    for (p=0;p<12u;++p) {
        uint32_t v;

        check(gm_anchor_vertex(
                  p/2u,p%2u,&v)==GM_OK,
              "anchor identity");

        check(gd_xyz(g,v,xyz[p])==GD_OK,
              "anchor coordinates");
    }

    for (p=0;p<12u;++p)
        for (q=0;q<12u;++q)
            gram[p][q]=cosine(xyz[p],xyz[q]);

    for (r=0;r<GM_A5_ORDER;++r) {
        unsigned anchor_image[12];
        unsigned seen=0;

        for (p=0;p<12u;++p) {
            unsigned image=apply(a,r,p*5u)/5u;

            check((seen&(1u<<image))==0u,
                  "anchor permutation");

            seen|=1u<<image;
            anchor_image[p]=image;

            for (q=0;q<5u;++q) {
                unsigned source=p*5u+q;
                unsigned next=p*5u+(q+1u)%5u;

                unsigned u=apply(a,r,source);
                unsigned v=apply(a,r,next);

                check(u/5u==image,
                      "anchor incidence");

                check(v/5u==image &&
                      v%5u==(u%5u+1u)%5u,
                      "cyclic orientation");
            }
        }

        check(seen==4095u,
              "all anchors");

        for (p=0;p<12u;++p) {
            check(
                anchor_image[p^1u]==
                (anchor_image[p]^1u),
                "antipodal conservation"
            );

            for (q=0;q<12u;++q)
                check(
                    fabs(
                        gram[p][q]-
                        gram[anchor_image[p]]
                            [anchor_image[q]]
                    )<1e-10,
                    "anchor Gram invariance"
                );
        }
    }

    puts("ANCHOR_PERMUTATIONS=PASS");
    puts("ANTIPODAL_AXIS_CONSERVATION=PASS");
    puts("CYCLIC_ORIENTATION_CONSERVATION=PASS");
    puts("ANCHOR_GRAM_CASES=8640");
}

static void stabilizers(const gm_a5_action *a)
{
    unsigned p,r;

    for (p=0;p<12u;++p) {
        unsigned anchor=0;
        unsigned axis=0;
        unsigned port=0;

        for (r=0;r<GM_A5_ORDER;++r) {
            unsigned q=apply(a,r,p*5u);

            if (q==p*5u)
                ++port;

            if (q/5u==p)
                ++anchor;

            if (q/10u==p/2u)
                ++axis;
        }

        check(port==1u,
              "port stabilizer");

        check(anchor==5u,
              "anchor stabilizer");

        check(axis==10u,
              "axis stabilizer");
    }

    puts("PORT_STABILIZER_ORDER=1");
    puts("ANCHOR_STABILIZER_ORDER=5");
    puts("AXIS_STABILIZER_ORDER=10");
}

static void furyan(
    const gd_index *g,
    const gm_a5_action *a
)
{
    fl_problem p={0};
    fl_certificate c;
    fl_certificate before_c;
    fl_statistics s;

    fl_port_binding original={0};
    fl_port_binding rotated;
    fl_port_binding recovered;
    fl_port_binding before;

    unsigned i,r;

    p.abi=FL_ABI_VERSION;
    p.operation_count=60u;

    p.edge_count=2u;
    p.edges[0]=(fl_edge){FL_ROUTE,0u,1u};
    p.edges[1]=(fl_edge){FL_MEMORY,1u,2u};

    p.tail_count=1u;
    p.tails[0]=(fl_tail){FL_ROUTE,2u,0u};

    original.abi=FL_GEOMETRY_ABI;
    original.operation_count=60u;

    for (i=0;i<60u;++i)
        original.port_index[i]=(uint8_t)i;

    check(fl_resolve(
              &p,UINT64_C(1000000),&c,&s)==FL_OK,
          "reference certificate");

    memcpy(&before_c,&c,sizeof(c));

    for (r=0;r<GM_A5_ORDER;++r) {
        uint32_t inverse;

        check(fl_rotate_binding(
                  g,a,&p,&original,r,
                  &rotated)==FL_OK,
              "rotate binding");

        check(fl_binding_validate(
                  g,&p,&rotated)==FL_OK,
              "rotated binding validity");

        check(fl_verify(&p,&c)==FL_OK,
              "abstract witness conservation");

        for (i=0;i<60u;++i) {
            fl_physical_operation op;
            uint32_t index;

            check(
                rotated.port_index[i]==
                apply(a,r,original.port_index[i]),
                "binding equivariance"
            );

            check(fl_bound_operation(
                      g,&p,&rotated,&c,i,&op)==FL_OK,
                  "rotated physical operation");

            check(op.rank==c.ranks[i],
                  "rank invariance");

            check(gm_port_encode(
                      op.port.key,&index)==GM_OK &&
                  index==rotated.port_index[i],
                  "rotated physical identity");
        }

        check(gm_a5_inverse(
                  a,r,&inverse)==GM_OK,
              "binding inverse");

        check(fl_rotate_binding(
                  g,a,&p,&rotated,inverse,
                  &recovered)==FL_OK,
              "inverse binding rotation");

        check(memcmp(
                  &original,&recovered,
                  sizeof(original))==0,
              "binding roundtrip");
    }

    check(memcmp(&c,&before_c,sizeof(c))==0,
          "certificate bytes conserved");

    memset(&rotated,0xA5,sizeof(rotated));
    memcpy(&before,&rotated,sizeof(rotated));

    check(fl_rotate_binding(
              g,a,&p,&original,60u,
              &rotated)==FL_INVALID,
          "invalid group refusal");

    check(memcmp(
              &rotated,&before,
              sizeof(rotated))==0,
          "invalid output conservation");

    original.port_index[59]=0u;

    check(fl_rotate_binding(
              g,a,&p,&original,0u,
              &rotated)==FL_INVALID,
          "invalid binding refusal");

    check(memcmp(
              &rotated,&before,
              sizeof(rotated))==0,
          "invalid binding output conservation");

    puts("FURYAN_ROTATIONS=60");
    puts("FURYAN_BOUND_OPERATION_CASES=3600");
    puts("FURYAN_BINDING_EQUIVARIANCE=PASS");
    puts("FURYAN_CERTIFICATE_CONSERVATION=PASS");
    puts("FURYAN_INVERSE_BINDING=PASS");
    puts("INVALID_OUTPUT_CONSERVATION=PASS");
}

static void invalid(const gm_a5_action *a)
{
    uint32_t out=UINT32_MAX;

    check(gm_a5_apply(
              a,60u,0u,&out)==GM_INVALID,
          "invalid element");

    check(gm_a5_apply(
              a,0u,60u,&out)==GM_INVALID,
          "invalid port");

    check(gm_a5_then(
              a,60u,0u,&out)==GM_INVALID,
          "invalid composition");

    check(gm_a5_inverse(
              a,60u,&out)==GM_INVALID,
          "invalid inverse");

    check(out==UINT32_MAX,
          "invalid output conservation");

    puts("GROUP_DOMAIN_REFUSAL=PASS");
}

int main(void)
{
    gd_index *g=NULL;

    gm_a5_action a;
    gm_a5_action b;
    gm_a5_action before;

    unsigned r,p;

    check(gd_create(&g)==GD_OK && g!=NULL,
          "geometry construction");

    check(gm_a5_build(g,&a)==GM_OK,
          "geometric group construction");

    check(gm_a5_build(g,&b)==GM_OK,
          "repeat group construction");

    check(memcmp(&a,&b,sizeof(a))==0,
          "deterministic construction");

    memcpy(&before,&a,sizeof(a));

    algebra(&a);
    regularity(&a);
    geometry(g,&a);
    stabilizers(&a);
    furyan(g,&a);
    invalid(&a);

    check(memcmp(&a,&before,sizeof(a))==0,
          "action conservation");

    check(gm_a5_build(NULL,&b)==GM_INVALID,
          "invalid construction");

    check(memcmp(&a,&b,sizeof(a))==0,
          "construction output conservation");

    printf("A5_ACTION_BYTES=%zu\n",sizeof(a));
    printf("GEODOME_PAYLOAD_BYTES=%zu\n",
           gd_payload_bytes(g));

    for (r=0;r<GM_A5_ORDER;++r) {
        printf("PERM=%u:",r);

        for (p=0;p<GM_PORT_COUNT;++p)
            printf("%02x",(unsigned)a.image[r][p]);

        putchar('\n');
    }

    gd_destroy(g);

    printf("SYMMETRY_CHECKS=%lu\n",checks);
    puts("ICOSAHEDRAL_ACTION=PASS");

    return 0;
}
