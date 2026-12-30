#include "elpis/furyan_locus.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FUEL UINT64_C(10000000)

static unsigned long checks;

static void check(int ok, const char *name)
{
    ++checks;

    if (!ok) {
        fprintf(stderr, "FAIL=%s CHECK=%lu\n", name, checks);
        exit(1);
    }
}

static void init(fl_problem *p, unsigned n)
{
    memset(p, 0, sizeof(*p));
    p->abi = FL_ABI_VERSION;
    p->operation_count = n;
}

static fl_status solve(
    const fl_problem *p,
    fl_certificate *c,
    fl_statistics *s
)
{
    fl_status result = fl_resolve(p, FUEL, c, s);

    check(s->fuel_used <= FUEL, "fuel bound");

    if (result == FL_OK)
        check(fl_verify(p, c) == FL_OK,
              "independent verifier");

    return result;
}

/*
 * Independent exhaustive reference for two-operation,
 * two-demand problems. No propagation or matching.
 */
static int brute(
    const fl_problem *p,
    fl_certificate *out
)
{
    fl_certificate c = {0};
    unsigned a, b, x, y;
    unsigned i;

    c.abi = FL_ABI_VERSION;
    c.operation_count = 2u;
    c.locus_count = p->tail_count;

    for (i = 0; i < p->edge_count; ++i)
        if (p->edges[i].kind != FL_PRECEDES)
            ++c.locus_count;

    check(c.locus_count <= 2u, "reference fixture");

    for (a = 0; a < 9u; ++a) {
        for (b = 0; b < 9u; ++b) {
            c.ranks[0] = (uint8_t)a;
            c.ranks[1] = (uint8_t)b;

            for (x = 0; x < 9u; ++x) {
                for (y = 0; y < 9u; ++y) {
                    c.loci[0] = (uint8_t)x;
                    c.loci[1] = (uint8_t)y;

                    if (fl_verify(p, &c) == FL_OK) {
                        *out = c;
                        return 1;
                    }
                }
            }
        }
    }

    return 0;
}

static void differential(void)
{
    fl_problem p;
    fl_certificate actual;
    fl_certificate expected;
    fl_statistics stats;

    unsigned k1, k2, a, b, lane, after;
    unsigned cases = 0;

    for (k1 = FL_PRECEDES; k1 <= FL_MEMORY; ++k1) {
        for (k2 = FL_PRECEDES; k2 <= FL_MEMORY; ++k2) {
            for (a = 0; a < 2u; ++a) {
                for (b = 0; b < 2u; ++b) {
                    int found;
                    fl_status result;

                    init(&p, 2u);

                    p.edge_count = 2u;

                    p.edges[0] = (fl_edge){
                        (uint8_t)k1,
                        (uint8_t)a,
                        (uint8_t)(1u-a)
                    };

                    p.edges[1] = (fl_edge){
                        (uint8_t)k2,
                        (uint8_t)b,
                        (uint8_t)(1u-b)
                    };

                    found = brute(&p, &expected);
                    result = solve(&p, &actual, &stats);

                    check(result ==
                          (found ? FL_OK : FL_UNSAT),
                          "edge SAT parity");

                    if (found) {
                        check(memcmp(
                            actual.ranks,
                            expected.ranks, 2u) == 0,
                            "edge rank parity");

                        check(memcmp(
                            actual.loci,
                            expected.loci,
                            actual.locus_count) == 0,
                            "edge locus parity");
                    }

                    ++cases;
                }
            }
        }
    }

    for (k1 = FL_PRECEDES; k1 <= FL_MEMORY; ++k1) {
        for (k2 = FL_ROUTE; k2 <= FL_MEMORY; ++k2) {
            for (a = 0; a < 2u; ++a) {
                for (lane = 0; lane < 2u; ++lane) {
                    for (after = 0; after < 2u; ++after) {
                        int found;
                        fl_status result;

                        init(&p, 2u);

                        p.edge_count = 1u;
                        p.tail_count = 1u;

                        p.edges[0] = (fl_edge){
                            (uint8_t)k1,
                            (uint8_t)a,
                            (uint8_t)(1u-a)
                        };

                        p.tails[0] = (fl_tail){
                            (uint8_t)k2,
                            (uint8_t)lane,
                            (uint8_t)after
                        };

                        found = brute(&p, &expected);
                        result = solve(&p, &actual, &stats);

                        check(result ==
                              (found ? FL_OK : FL_UNSAT),
                              "mixed SAT parity");

                        if (found) {
                            check(memcmp(
                                actual.ranks,
                                expected.ranks, 2u) == 0,
                                "mixed rank parity");

                            check(memcmp(
                                actual.loci,
                                expected.loci,
                                actual.locus_count) == 0,
                                "mixed locus parity");
                        }

                        ++cases;
                    }
                }
            }
        }
    }

    printf("EXHAUSTIVE_REFERENCE_CASES=%u\n", cases);
    puts("SAT_UNSAT_REFERENCE_PARITY=PASS");
    puts("LEXICOGRAPHIC_REFERENCE_PARITY=PASS");
}

static void matching_counterexample(void)
{
    fl_problem p;
    fl_certificate c;
    fl_statistics s;

    /*
     * Force operation ranks to 0,1,...,8 using a chain.
     * Lane 0 has:
     *   tail after rank 0: {1,...,8}
     *   MEMORY edge 0->2: {1}
     *
     * Non-PRECEDES edge order precedes tails.
     * The unique earliest placement is edge=1, tail=2.
     */
    unsigned i;

    init(&p, 9u);

    for (i = 0; i < 8u; ++i)
        p.edges[i] = (fl_edge){
            FL_PRECEDES,
            (uint8_t)i,
            (uint8_t)(i+1u)
        };

    p.edge_count = 9u;
    p.edges[8] = (fl_edge){FL_MEMORY, 0u, 2u};

    p.tail_count = 1u;
    p.tails[0] = (fl_tail){FL_ROUTE, 0u, 0u};

    check(solve(&p, &c, &s) == FL_OK,
          "fixed rank matching");

    check(c.loci[0] == 1u && c.loci[1] == 2u,
          "fixed rank witness");

    /*
     * Reverse the difficulty: broad demand comes first.
     * MEMORY 0->8 allows 1..7.
     * MEMORY 0->2 allows only 1.
     * A naive greedy allocator fails; exact matching must
     * choose 2 for the first demand and 1 for the second.
     */
    p.tail_count = 0u;
    p.edge_count = 10u;

    p.edges[8] = (fl_edge){FL_MEMORY, 0u, 8u};
    p.edges[9] = (fl_edge){FL_MEMORY, 0u, 2u};

    check(solve(&p, &c, &s) == FL_OK,
          "greedy counterexample");

    check(c.loci[0] == 2u && c.loci[1] == 1u,
          "matching preserves future feasibility");

    p.edge_count = 11u;
    p.edges[10] = (fl_edge){FL_MEMORY, 0u, 2u};

    check(solve(&p, &c, &s) == FL_UNSAT,
          "Hall deficiency");

    puts("GREEDY_COUNTEREXAMPLE=PASS");
    puts("HALL_DEFICIENCY=PASS");
}

static void fuel_controls(void)
{
    fl_problem p;
    fl_certificate c;
    fl_certificate before;
    fl_certificate reference;
    fl_statistics s;
    uint64_t exact;
    uint64_t budget;

    init(&p, 3u);

    p.edge_count = 2u;
    p.edges[0] = (fl_edge){FL_ROUTE, 0u, 1u};
    p.edges[1] = (fl_edge){FL_MEMORY, 1u, 2u};

    check(solve(&p, &reference, &s) == FL_OK,
          "fuel reference");

    exact = s.fuel_used;

    for (budget = 0; budget < exact; ++budget) {
        memset(&c, 0xA5, sizeof(c));
        memcpy(&before, &c, sizeof(c));

        check(fl_resolve(&p, budget, &c, &s) ==
              FL_INDETERMINATE,
              "fuel exhaustion");

        check(s.fuel_used <= budget,
              "fuel conservation");

        check(memcmp(&c, &before, sizeof(c)) == 0,
              "no partial publication");
    }

    check(fl_resolve(&p, exact, &c, &s) == FL_OK,
          "exact fuel");

    check(memcmp(&c, &reference, sizeof(c)) == 0,
          "exact fuel certificate");

    printf("SAT_EXACT_FUEL=%llu\n",
           (unsigned long long)exact);

    p.edges[1] = (fl_edge){FL_PRECEDES, 1u, 0u};

    memset(&c, 0xA5, sizeof(c));
    memcpy(&before, &c, sizeof(c));

    check(solve(&p, &c, &s) == FL_UNSAT,
          "cycle UNSAT");

    exact = s.fuel_used;

    check(memcmp(&c, &before, sizeof(c)) == 0,
          "UNSAT output conserved");

    for (budget = 0; budget < exact; ++budget) {
        check(fl_resolve(&p, budget, &c, &s) ==
              FL_INDETERMINATE,
              "incomplete UNSAT proof");

        check(memcmp(&c, &before, sizeof(c)) == 0,
              "incomplete proof output conserved");
    }

    check(fl_resolve(&p, exact, &c, &s) == FL_UNSAT,
          "exact UNSAT fuel");

    printf("UNSAT_EXACT_FUEL=%llu\n",
           (unsigned long long)exact);

    puts("ALL_SMALLER_FUEL_BUDGETS=PASS");
    puts("CERTIFICATE_OUTPUT_CONSERVATION=PASS");
}

static void capacity(void)
{
    fl_problem p;
    fl_problem before;
    fl_certificate c;
    fl_statistics s;

    unsigned lane, rank, i = 0;

    init(&p, FL_MAX_OPERATIONS);

    p.tail_count = FL_MAX_LOCI;

    for (lane = 0; lane < FL_MAX_OPERATIONS; ++lane) {
        for (rank = 1; rank < FL_RANKS; ++rank) {
            p.tails[i++] = (fl_tail){
                FL_MEMORY,
                (uint8_t)lane,
                (uint8_t)lane
            };
        }
    }

    memcpy(&before, &p, sizeof(p));

    check(solve(&p, &c, &s) == FL_OK,
          "maximum capacity SAT");

    check(c.locus_count == FL_MAX_LOCI,
          "maximum capacity witness");

    for (lane = 0; lane < FL_MAX_OPERATIONS; ++lane)
        check(c.ranks[lane] == 0u,
              "maximum capacity rank");

    for (i = 0; i < FL_MAX_LOCI; ++i)
        check(c.loci[i] == (uint8_t)(i%8u+1u),
              "maximum capacity locus");

    check(memcmp(&p, &before, sizeof(p)) == 0,
          "maximum capacity input conserved");

    printf("FULL_CAPACITY_FUEL=%llu\n",
           (unsigned long long)s.fuel_used);

    printf("FULL_CAPACITY_MATCHING_STEPS=%llu\n",
           (unsigned long long)s.matching_steps);

    printf("FULL_CAPACITY_RANK_NODES=%llu\n",
           (unsigned long long)s.rank_nodes);

    p.tails[8].lane = 0u;

    check(solve(&p, &c, &s) == FL_UNSAT,
          "nine demands in one lane");

    puts("FULL_CAPACITY_RESOLUTION=PASS");
    puts("STATIC_LANE_CAPACITY_PROOF=PASS");
}

static void malformed(void)
{
    fl_problem p;
    fl_certificate c;
    fl_certificate before;
    fl_statistics s;
    fl_statistics before_s;

    init(&p, 0u);

    check(solve(&p, &c, &s) == FL_OK,
          "empty problem");

    check(c.operation_count == 0u &&
          c.locus_count == 0u,
          "empty witness");

    memset(&c, 0xA5, sizeof(c));
    memset(&s, 0xA5, sizeof(s));

    memcpy(&before, &c, sizeof(c));
    memcpy(&before_s, &s, sizeof(s));

    p.abi = 99u;

    check(fl_resolve(&p, FUEL, &c, &s) == FL_INVALID,
          "invalid ABI");

    check(memcmp(&c, &before, sizeof(c)) == 0,
          "invalid certificate conservation");

    check(memcmp(&s, &before_s, sizeof(s)) == 0,
          "invalid statistics conservation");

    puts("INVALID_INPUT_CONSERVATION=PASS");
}

int main(void)
{
    differential();
    matching_counterexample();
    fuel_controls();
    capacity();
    malformed();

    printf("RESOLVER_CHECKS=%lu\n", checks);
    puts("FURYAN_R1_RESOLVE=PASS");

    return 0;
}
