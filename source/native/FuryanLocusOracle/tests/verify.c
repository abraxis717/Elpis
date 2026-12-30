#include "elpis/furyan_locus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;

static void check(int condition, const char *name)
{
    ++checks;

    if (!condition) {
        fprintf(stderr, "FAIL=%s CHECK=%lu\n", name, checks);
        exit(1);
    }
}

static void init(fl_problem *p, fl_certificate *c, uint32_t n)
{
    memset(p, 0, sizeof(*p));
    memset(c, 0, sizeof(*c));

    p->abi = FL_ABI_VERSION;
    c->abi = FL_ABI_VERSION;

    p->operation_count = n;
    c->operation_count = n;
}

static void exhaustive_edges(void)
{
    fl_problem p;
    fl_certificate c;
    unsigned kind, a, b, r;

    init(&p, &c, 2u);
    p.edge_count = 1u;

    for (kind = FL_PRECEDES; kind <= FL_MEMORY; ++kind) {
        p.edges[0] = (fl_edge){(uint8_t)kind, 0u, 1u};

        c.locus_count = kind == FL_PRECEDES ? 0u : 1u;

        for (a = 0; a <= 9u; ++a) {
            for (b = 0; b <= 9u; ++b) {
                for (r = 0; r <= 9u; ++r) {
                    int expected;

                    c.ranks[0] = (uint8_t)a;
                    c.ranks[1] = (uint8_t)b;
                    c.loci[0] = (uint8_t)r;

                    expected = a < 9u && b < 9u;

                    if (kind == FL_PRECEDES)
                        expected = expected && b > a;
                    else
                        expected = expected &&
                            b >= a + 2u &&
                            r > a && r < b;

                    check(
                        (fl_verify(&p, &c) == FL_OK) ==
                        expected,
                        "exhaustive edge"
                    );
                }
            }
        }
    }

    puts("EXHAUSTIVE_EDGE_CASES=3000");
}

static void exhaustive_tails(void)
{
    fl_problem p;
    fl_certificate c;
    unsigned a, b, r;

    init(&p, &c, 2u);
    p.tail_count = 1u;
    p.tails[0] = (fl_tail){FL_MEMORY, 1u, 0u};
    c.locus_count = 1u;

    for (a = 0; a <= 9u; ++a) {
        for (b = 0; b <= 9u; ++b) {
            for (r = 0; r <= 9u; ++r) {
                int expected =
                    a < 9u && b < 9u && r < 9u &&
                    r > a && r != b;

                c.ranks[0] = (uint8_t)a;
                c.ranks[1] = (uint8_t)b;
                c.loci[0] = (uint8_t)r;

                check(
                    (fl_verify(&p, &c) == FL_OK) ==
                    expected,
                    "exhaustive tail"
                );
            }
        }
    }

    puts("EXHAUSTIVE_TAIL_CASES=1000");
}

static void occupancy(void)
{
    fl_problem p;
    fl_certificate c;
    unsigned a, b;

    init(&p, &c, 3u);

    p.edge_count = 2u;
    p.edges[0] = (fl_edge){FL_ROUTE, 0u, 2u};
    p.edges[1] = (fl_edge){FL_ROUTE, 1u, 2u};

    c.ranks[0] = 0u;
    c.ranks[1] = 0u;
    c.ranks[2] = 8u;
    c.locus_count = 2u;

    for (a = 0; a < 9u; ++a) {
        for (b = 0; b < 9u; ++b) {
            int expected =
                a > 0u && a < 8u &&
                b > 0u && b < 8u &&
                a != b;

            c.loci[0] = (uint8_t)a;
            c.loci[1] = (uint8_t)b;

            check(
                (fl_verify(&p, &c) == FL_OK) ==
                expected,
                "same lane injection"
            );
        }
    }

    p.edges[1].kind = FL_MEMORY;
    c.loci[0] = 3u;
    c.loci[1] = 3u;

    check(fl_verify(&p, &c) == FL_OK,
          "distinct lanes may share rank");

    p.tail_count = 1u;
    p.tails[0] = (fl_tail){FL_MEMORY, 2u, 0u};
    c.locus_count = 3u;
    c.loci[2] = 3u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "edge tail collision");

    c.loci[2] = 4u;

    check(fl_verify(&p, &c) == FL_OK,
          "edge tail distinct");

    puts("LANE_INJECTION=PASS");
}

static void capacity(void)
{
    fl_problem p;
    fl_certificate c;
    fl_problem before_p;
    fl_certificate before_c;
    unsigned lane, rank, i = 0;

    init(&p, &c, FL_MAX_OPERATIONS);

    p.tail_count = FL_MAX_LOCI;
    c.locus_count = FL_MAX_LOCI;

    for (lane = 0; lane < FL_MAX_OPERATIONS; ++lane) {
        for (rank = 1; rank < FL_RANKS; ++rank) {
            p.tails[i] = (fl_tail){
                FL_MEMORY, (uint8_t)lane, (uint8_t)lane
            };
            c.loci[i] = (uint8_t)rank;
            ++i;
        }
    }

    check(i == FL_MAX_LOCI, "full fixture");

    memcpy(&before_p, &p, sizeof(p));
    memcpy(&before_c, &c, sizeof(c));

    for (i = 0; i < 10000u; ++i)
        check(fl_verify(&p, &c) == FL_OK,
              "full capacity");

    check(memcmp(&before_p, &p, sizeof(p)) == 0,
          "problem conserved");

    check(memcmp(&before_c, &c, sizeof(c)) == 0,
          "certificate conserved");

    c.loci[479] = 7u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "last locus collision");

    p.edge_count = 1u;
    p.edges[0] = (fl_edge){FL_ROUTE, 0u, 1u};

    check(fl_validate(&p) == FL_CAPACITY,
          "one demand beyond capacity");

    puts("FULL_CAPACITY_OPERATIONS=60");
    puts("FULL_CAPACITY_LOCI=480");
    puts("FULL_CAPACITY_REPETITIONS=10000");
    puts("INPUT_CONSERVATION=PASS");
}

static void malformed(void)
{
    fl_problem p;
    fl_certificate c;

    init(&p, &c, 0u);

    check(fl_verify(&p, &c) == FL_OK,
          "empty problem");

    check(fl_validate(NULL) == FL_INVALID,
          "null problem");

    check(fl_verify(&p, NULL) == FL_BAD_WITNESS,
          "null witness");

    p.abi = 99u;
    check(fl_validate(&p) == FL_INVALID,
          "wrong problem ABI");

    init(&p, &c, 2u);
    c.abi = 99u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "wrong certificate ABI");

    c.abi = FL_ABI_VERSION;
    c.operation_count = 1u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "wrong operation count");

    c.operation_count = 2u;
    c.locus_count = 1u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "extra locus");

    p.edge_count = FL_MAX_EDGES + 1u;
    check(fl_validate(&p) == FL_CAPACITY,
          "edge capacity");

    p.edge_count = 0u;
    p.tail_count = FL_MAX_TAILS + 1u;

    check(fl_validate(&p) == FL_CAPACITY,
          "tail capacity");

    p.tail_count = 0u;
    p.operation_count = FL_MAX_OPERATIONS + 1u;

    check(fl_validate(&p) == FL_CAPACITY,
          "operation capacity");

    init(&p, &c, 2u);

    p.edge_count = 1u;
    p.edges[0] = (fl_edge){99u, 0u, 1u};

    check(fl_validate(&p) == FL_INVALID,
          "invalid relation");

    p.edges[0] = (fl_edge){FL_ROUTE, 0u, 2u};

    check(fl_validate(&p) == FL_INVALID,
          "invalid destination");

    p.edges[0] = (fl_edge){FL_PRECEDES, 0u, 0u};

    check(fl_validate(&p) == FL_OK,
          "self edge structural validity");

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "self edge cannot satisfy");

    p.edge_count = 2u;
    p.edges[0] = (fl_edge){FL_PRECEDES, 0u, 1u};
    p.edges[1] = (fl_edge){FL_PRECEDES, 1u, 0u};
    c.ranks[1] = 1u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "cycle refusal");

    p.edge_count = 1u;
    p.edges[0] = (fl_edge){FL_ROUTE, 0u, 1u};
    c.ranks[1] = 8u;

    check(fl_verify(&p, &c) == FL_BAD_WITNESS,
          "missing locus");

    p.edge_count = 0u;
    p.tail_count = 1u;
    p.tails[0] = (fl_tail){FL_PRECEDES, 0u, 1u};

    check(fl_validate(&p) == FL_INVALID,
          "invalid tail kind");

    p.tails[0] = (fl_tail){FL_MEMORY, 2u, 1u};

    check(fl_validate(&p) == FL_INVALID,
          "invalid tail lane");

    puts("MALFORMED_INPUT_CONTROLS=PASS");
}

int main(void)
{
    exhaustive_edges();
    exhaustive_tails();
    occupancy();
    capacity();
    malformed();

    printf("PROBLEM_BYTES=%zu\n", sizeof(fl_problem));
    printf("CERTIFICATE_BYTES=%zu\n", sizeof(fl_certificate));
    printf("OCCUPANCY_WORKSPACE_BYTES=%zu\n",
           sizeof(uint16_t) * FL_MAX_OPERATIONS);
    printf("CHECKS=%lu\n", checks);

    puts("FURYAN_R1_VERIFY=PASS");
    return 0;
}
