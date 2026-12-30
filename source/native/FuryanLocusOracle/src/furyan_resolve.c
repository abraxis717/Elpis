#include "elpis/furyan_locus.h"

#include <stddef.h>
#include <string.h>

#define FL_UNASSIGNED UINT8_MAX
#define FL_ALL_RANKS UINT16_C(511)
#define FL_LANE_SLOTS 8u

typedef struct {
    uint8_t low[FL_MAX_OPERATIONS];
    uint8_t high[FL_MAX_OPERATIONS];
} fl_domain;

typedef struct {
    uint16_t allowed;
    uint16_t identity;
} fl_demand;

typedef struct {
    uint64_t remaining;
    fl_statistics stats;
} fl_meter;

typedef struct {
    fl_domain domains[FL_MAX_OPERATIONS + 1u];
    uint8_t next_rank[FL_MAX_OPERATIONS];
    uint8_t ranks[FL_MAX_OPERATIONS];

    fl_demand demands[FL_MAX_OPERATIONS][FL_LANE_SLOTS];
    uint8_t lane_count[FL_MAX_OPERATIONS];

    const uint16_t *unavailable;
    fl_certificate candidate;
} fl_workspace;

static int fl_charge(fl_meter *m)
{
    if (m->remaining == 0u)
        return 0;

    --m->remaining;
    ++m->stats.fuel_used;
    return 1;
}

/*
 * Return 1 for a consistent domain, 0 for contradiction,
 * -1 for exhausted fuel.
 */
static int fl_propagate(
    const fl_problem *p,
    fl_domain *d,
    fl_meter *m
)
{
    int changed;
    uint32_t i;

    do {
        if (!fl_charge(m))
            return -1;

        ++m->stats.propagation_passes;
        changed = 0;

        for (i = 0; i < p->edge_count; ++i) {
            const fl_edge *e = &p->edges[i];

            unsigned a = e->source;
            unsigned b = e->destination;

            unsigned gap =
                e->kind == FL_PRECEDES ? 1u : 2u;

            unsigned lower;
            int upper;

            if (!fl_charge(m))
                return -1;

            lower = (unsigned)d->low[a] + gap;
            upper = (int)d->high[b] - (int)gap;

            if (lower > d->high[b] ||
                upper < (int)d->low[a])
                return 0;

            if (lower > d->low[b]) {
                d->low[b] = (uint8_t)lower;
                changed = 1;
            }

            if (upper < (int)d->high[a]) {
                d->high[a] = (uint8_t)upper;
                changed = 1;
            }
        }

        /*
         * Every tail needs a rank strictly after its
         * referenced operation. Rank 8 is therefore
         * impossible for that referenced operation.
         */
        for (i = 0; i < p->tail_count; ++i) {
            unsigned a = p->tails[i].after;

            if (!fl_charge(m))
                return -1;

            if (d->low[a] >= FL_RANKS - 1u)
                return 0;

            if (d->high[a] == FL_RANKS - 1u) {
                d->high[a] = FL_RANKS - 2u;
                changed = 1;
            }
        }
    } while (changed);

    return 1;
}

static uint16_t fl_interval(
    unsigned lower,
    unsigned upper
)
{
    uint16_t mask = 0;
    unsigned r;

    for (r = lower; r <= upper && r < FL_RANKS; ++r)
        mask = (uint16_t)(mask | (uint16_t)(1u << r));

    return mask;
}

static int fl_add_demand(
    fl_workspace *w,
    unsigned lane,
    unsigned identity,
    uint16_t allowed
)
{
    unsigned n = w->lane_count[lane];

    allowed = (uint16_t)(
        allowed &
        (uint16_t)~(uint16_t)(1u << w->ranks[lane])
    );

    if (w->unavailable != NULL)
        allowed = (uint16_t)(
            allowed & (uint16_t)~w->unavailable[lane]
        );

    if (n >= FL_LANE_SLOTS || allowed == 0u)
        return 0;

    w->demands[lane][n].allowed = allowed;
    w->demands[lane][n].identity = (uint16_t)identity;
    w->lane_count[lane] = (uint8_t)(n + 1u);

    return 1;
}

/*
 * Exact augmenting-path bipartite matching.
 *
 * At most eight demand vertices and nine rank vertices.
 * No recursion. A previously selected prefix is represented
 * by blocked rank bits and excluded demand indices.
 */
static int fl_matchable(
    const fl_demand *demands,
    unsigned count,
    unsigned first,
    uint16_t blocked,
    fl_meter *m
)
{
    int owner[FL_RANKS];
    unsigned root;
    unsigned r;

    for (r = 0; r < FL_RANKS; ++r)
        owner[r] = -1;

    for (root = first; root < count; ++root) {
        uint8_t queue[FL_LANE_SLOTS];
        int parent_rank[FL_LANE_SLOTS];
        int parent_demand[FL_RANKS];

        unsigned head = 0;
        unsigned tail = 1;

        uint16_t visited_ranks = blocked;
        uint16_t visited_demands =
            (uint16_t)(1u << root);

        int free_rank = -1;

        queue[0] = (uint8_t)root;

        for (r = 0; r < FL_LANE_SLOTS; ++r)
            parent_rank[r] = -1;

        for (r = 0; r < FL_RANKS; ++r)
            parent_demand[r] = -1;

        while (head < tail && free_rank < 0) {
            unsigned d = queue[head++];

            for (r = 0; r < FL_RANKS; ++r) {
                uint16_t bit = (uint16_t)(1u << r);
                int prior;

                if (!fl_charge(m))
                    return -1;

                ++m->stats.matching_steps;

                if ((demands[d].allowed & bit) == 0u ||
                    (visited_ranks & bit) != 0u)
                    continue;

                visited_ranks =
                    (uint16_t)(visited_ranks | bit);

                parent_demand[r] = (int)d;
                prior = owner[r];

                if (prior < 0) {
                    free_rank = (int)r;
                    break;
                }

                bit = (uint16_t)(1u << (unsigned)prior);

                if ((visited_demands & bit) != 0u)
                    continue;

                visited_demands =
                    (uint16_t)(visited_demands | bit);

                parent_rank[prior] = (int)r;

                if (tail >= FL_LANE_SLOTS)
                    return 0;

                queue[tail++] = (uint8_t)prior;
            }
        }

        if (free_rank < 0)
            return 0;

        while (free_rank >= 0) {
            int d = parent_demand[free_rank];
            int previous;

            if (!fl_charge(m))
                return -1;

            ++m->stats.matching_steps;

            previous = parent_rank[d];
            owner[free_rank] = d;
            free_rank = previous;
        }
    }

    return 1;
}

/*
 * Choose the lexicographically smallest feasible witness
 * in R1 demand order.
 *
 * A greedy candidate is retained only if exact matching
 * proves that all remaining demands can still be placed.
 */
static int fl_assign_lane(
    const fl_demand *demands,
    unsigned count,
    fl_certificate *c,
    fl_meter *m
)
{
    uint16_t blocked = 0;
    unsigned i;

    for (i = 0; i < count; ++i) {
        unsigned r;
        int selected = 0;

        for (r = 0; r < FL_RANKS; ++r) {
            uint16_t bit = (uint16_t)(1u << r);
            int feasible;

            if (!fl_charge(m))
                return -1;

            ++m->stats.matching_steps;

            if ((demands[i].allowed & bit) == 0u ||
                (blocked & bit) != 0u)
                continue;

            feasible = fl_matchable(
                demands,
                count,
                i + 1u,
                (uint16_t)(blocked | bit),
                m
            );

            if (feasible < 0)
                return -1;

            if (feasible == 0)
                continue;

            c->loci[demands[i].identity] = (uint8_t)r;
            blocked = (uint16_t)(blocked | bit);
            selected = 1;
            break;
        }

        if (!selected)
            return 0;
    }

    return 1;
}

static int fl_complete(
    const fl_problem *p,
    fl_workspace *w,
    fl_meter *m
)
{
    uint32_t i;
    unsigned cursor = 0;

    ++m->stats.complete_assignments;

    memset(w->lane_count, 0, sizeof(w->lane_count));
    memset(&w->candidate, 0, sizeof(w->candidate));

    w->candidate.abi = FL_ABI_VERSION;
    w->candidate.operation_count = p->operation_count;

    memcpy(
        w->candidate.ranks,
        w->ranks,
        p->operation_count
    );

    for (i = 0; i < p->edge_count; ++i) {
        const fl_edge *e = &p->edges[i];
        unsigned a;
        unsigned b;
        unsigned lane;

        if (!fl_charge(m))
            return -1;

        if (e->kind == FL_PRECEDES)
            continue;

        a = w->ranks[e->source];
        b = w->ranks[e->destination];

        if (b < a + 2u)
            return 0;

        lane = e->kind == FL_ROUTE
            ? e->destination : e->source;

        if (!fl_add_demand(
                w, lane, cursor,
                fl_interval(a + 1u, b - 1u)))
            return 0;

        ++cursor;
    }

    for (i = 0; i < p->tail_count; ++i) {
        const fl_tail *t = &p->tails[i];

        if (!fl_charge(m))
            return -1;

        if (!fl_add_demand(
                w, t->lane, cursor,
                fl_interval(
                    (unsigned)w->ranks[t->after] + 1u,
                    FL_RANKS - 1u)))
            return 0;

        ++cursor;
    }

    w->candidate.locus_count = cursor;

    for (i = 0; i < p->operation_count; ++i) {
        int result;

        if (!fl_charge(m))
            return -1;

        result = fl_assign_lane(
            w->demands[i],
            w->lane_count[i],
            &w->candidate,
            m
        );

        if (result != 1)
            return result;
    }

    return 1;
}


static int fl_mask_witness(
    const fl_problem *p,
    const fl_certificate *c,
    const uint16_t *unavailable
)
{
    uint32_t i;
    unsigned cursor = 0;

    if (unavailable == NULL)
        return 1;

    for (i = 0; i < p->operation_count; ++i) {
        if (unavailable[i] &
            (uint16_t)(1u << c->ranks[i]))
            return 0;
    }

    for (i = 0; i < p->edge_count; ++i) {
        const fl_edge *e = &p->edges[i];
        unsigned lane;

        if (e->kind == FL_PRECEDES)
            continue;

        lane = e->kind == FL_ROUTE
            ? e->destination : e->source;

        if (unavailable[lane] &
            (uint16_t)(1u << c->loci[cursor++]))
            return 0;
    }

    for (i = 0; i < p->tail_count; ++i) {
        unsigned lane = p->tails[i].lane;

        if (unavailable[lane] &
            (uint16_t)(1u << c->loci[cursor++]))
            return 0;
    }

    return cursor == c->locus_count;
}

static fl_status fl_resolve_impl(
    const fl_problem *p,
    const uint16_t *unavailable,
    uint64_t fuel,
    fl_certificate *certificate,
    fl_statistics *statistics
)
{
    fl_workspace w;
    fl_meter meter = {0};
    uint8_t demand_count[FL_MAX_OPERATIONS] = {0};

    fl_status status = fl_validate(p);
    unsigned depth = 0;
    uint32_t i;
    int consistent;

    if (status != FL_OK)
        return status;

    if (certificate == NULL || statistics == NULL)
        return FL_INVALID;

    if (unavailable != NULL) {
        for (i = 0; i < p->operation_count; ++i) {
            if ((unavailable[i] & FL_ALL_RANKS)
                != unavailable[i])
                return FL_INVALID;
        }
    }

    meter.remaining = fuel;

    if (!fl_charge(&meter)) {
        status = FL_INDETERMINATE;
        goto done;
    }

    memset(&w, 0, sizeof(w));
    w.unavailable = unavailable;

    /*
     * Static lane capacity proof, independent of ranks.
     */
    for (i = 0; i < p->edge_count; ++i) {
        const fl_edge *e = &p->edges[i];
        unsigned lane;

        if (!fl_charge(&meter)) {
            status = FL_INDETERMINATE;
            goto done;
        }

        if (e->kind == FL_PRECEDES)
            continue;

        lane = e->kind == FL_ROUTE
            ? e->destination : e->source;

        if (++demand_count[lane] > FL_LANE_SLOTS) {
            status = FL_UNSAT;
            goto done;
        }
    }

    for (i = 0; i < p->tail_count; ++i) {
        unsigned lane = p->tails[i].lane;

        if (!fl_charge(&meter)) {
            status = FL_INDETERMINATE;
            goto done;
        }

        if (++demand_count[lane] > FL_LANE_SLOTS) {
            status = FL_UNSAT;
            goto done;
        }
    }

    for (i = 0; i < p->operation_count; ++i)
        w.domains[0].high[i] = FL_RANKS - 1u;

    consistent = fl_propagate(
        p, &w.domains[0], &meter
    );

    if (consistent < 0) {
        status = FL_INDETERMINATE;
        goto done;
    }

    if (consistent == 0) {
        status = FL_UNSAT;
        goto done;
    }

    w.next_rank[0] = w.domains[0].low[0];

    /*
     * Iterative depth-first rank search.
     * Each depth has a private propagated domain snapshot.
     * No recursive call stack and no dynamic allocation.
     */
    for (;;) {
        fl_domain *parent;
        unsigned rank;

        if (!fl_charge(&meter)) {
            status = FL_INDETERMINATE;
            goto done;
        }

        if (depth == p->operation_count) {
            int result = fl_complete(p, &w, &meter);

            if (result < 0) {
                status = FL_INDETERMINATE;
                goto done;
            }

            if (result == 1) {
                /*
                 * Charge the final independent verification
                 * as one unit per active descriptor entry.
                 */
                uint64_t cost =
                    UINT64_C(1) +
                    p->operation_count +
                    p->edge_count +
                    p->tail_count;

                if (unavailable != NULL)
                    cost += p->operation_count +
                            p->edge_count +
                            p->tail_count;

                if (meter.remaining < cost) {
                    status = FL_INDETERMINATE;
                    goto done;
                }

                meter.remaining -= cost;
                meter.stats.fuel_used += cost;

                if (fl_verify(p, &w.candidate) != FL_OK ||
                    !fl_mask_witness(
                        p, &w.candidate, unavailable
                    )) {
                    status = FL_INVALID;
                    goto done;
                }

                *certificate = w.candidate;
                status = FL_OK;
                goto done;
            }

            if (depth == 0u) {
                status = FL_UNSAT;
                goto done;
            }

            --depth;
            continue;
        }

        parent = &w.domains[depth];
        rank = w.next_rank[depth];

        if (rank > parent->high[depth]) {
            if (depth == 0u) {
                status = FL_UNSAT;
                goto done;
            }

            --depth;
            continue;
        }

        w.next_rank[depth] = (uint8_t)(rank + 1u);

        if (unavailable != NULL &&
            (unavailable[depth] &
             (uint16_t)(1u << rank)) != 0u)
            continue;

        w.ranks[depth] = (uint8_t)rank;

        w.domains[depth + 1u] = *parent;
        w.domains[depth + 1u].low[depth] = (uint8_t)rank;
        w.domains[depth + 1u].high[depth] = (uint8_t)rank;

        ++meter.stats.rank_nodes;

        consistent = fl_propagate(
            p, &w.domains[depth + 1u], &meter
        );

        if (consistent < 0) {
            status = FL_INDETERMINATE;
            goto done;
        }

        if (consistent == 0)
            continue;

        ++depth;

        if (depth < p->operation_count)
            w.next_rank[depth] =
                w.domains[depth].low[depth];
    }

done:
    *statistics = meter.stats;
    return status;
}


fl_status fl_resolve(
    const fl_problem *p,
    uint64_t fuel,
    fl_certificate *certificate,
    fl_statistics *statistics
)
{
    return fl_resolve_impl(
        p, NULL, fuel, certificate, statistics
    );
}

fl_status fl_resolve_masked(
    const fl_problem *p,
    const uint16_t unavailable[FL_MAX_OPERATIONS],
    uint64_t fuel,
    fl_certificate *certificate,
    fl_statistics *statistics
)
{
    if (unavailable == NULL)
        return FL_INVALID;

    return fl_resolve_impl(
        p, unavailable, fuel, certificate, statistics
    );
}
