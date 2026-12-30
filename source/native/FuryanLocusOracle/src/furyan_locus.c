#include "elpis/furyan_locus.h"

#include <stddef.h>

_Static_assert(FL_RANKS <= 16u, "rank mask capacity");
_Static_assert(FL_MAX_OPERATIONS <= 255u, "operation index");
_Static_assert(FL_MAX_LOCI == FL_MAX_OPERATIONS * 8u,
               "locus capacity");

static int fl_relation_kind(uint8_t kind)
{
    return kind == FL_PRECEDES ||
           kind == FL_ROUTE ||
           kind == FL_MEMORY;
}

static int fl_locus_kind(uint8_t kind)
{
    return kind == FL_ROUTE || kind == FL_MEMORY;
}

fl_status fl_validate(const fl_problem *p)
{
    uint32_t i;
    uint32_t demands;

    if (p == NULL || p->abi != FL_ABI_VERSION)
        return FL_INVALID;

    if (p->operation_count > FL_MAX_OPERATIONS ||
        p->edge_count > FL_MAX_EDGES ||
        p->tail_count > FL_MAX_TAILS)
        return FL_CAPACITY;

    demands = p->tail_count;

    for (i = 0; i < p->edge_count; ++i) {
        const fl_edge *edge = &p->edges[i];

        if (!fl_relation_kind(edge->kind) ||
            edge->source >= p->operation_count ||
            edge->destination >= p->operation_count)
            return FL_INVALID;

        if (edge->kind != FL_PRECEDES)
            ++demands;
    }

    for (i = 0; i < p->tail_count; ++i) {
        const fl_tail *tail = &p->tails[i];

        if (!fl_locus_kind(tail->kind) ||
            tail->lane >= p->operation_count ||
            tail->after >= p->operation_count)
            return FL_INVALID;
    }

    if (demands > FL_MAX_LOCI)
        return FL_CAPACITY;

    return FL_OK;
}

static fl_status fl_place(
    uint16_t *occupied,
    uint8_t rank,
    unsigned lower,
    unsigned upper
)
{
    uint16_t bit;

    if (rank >= FL_RANKS ||
        (unsigned)rank < lower ||
        (unsigned)rank > upper)
        return FL_BAD_WITNESS;

    bit = (uint16_t)(1u << rank);

    if ((*occupied & bit) != 0u)
        return FL_BAD_WITNESS;

    *occupied = (uint16_t)(*occupied | bit);
    return FL_OK;
}

fl_status fl_verify(
    const fl_problem *p,
    const fl_certificate *c
)
{
    uint16_t occupied[FL_MAX_OPERATIONS] = {0};
    uint32_t i;
    uint32_t cursor = 0;
    fl_status status = fl_validate(p);

    if (status != FL_OK)
        return status;

    if (c == NULL ||
        c->abi != FL_ABI_VERSION ||
        c->operation_count != p->operation_count ||
        c->locus_count > FL_MAX_LOCI)
        return FL_BAD_WITNESS;

    for (i = 0; i < p->operation_count; ++i) {
        uint8_t rank = c->ranks[i];

        if (rank >= FL_RANKS)
            return FL_BAD_WITNESS;

        occupied[i] = (uint16_t)(1u << rank);
    }

    for (i = 0; i < p->edge_count; ++i) {
        const fl_edge *edge = &p->edges[i];
        unsigned a = c->ranks[edge->source];
        unsigned b = c->ranks[edge->destination];
        unsigned gap =
            edge->kind == FL_PRECEDES ? 1u : 2u;

        uint8_t lane;

        if (b < a + gap)
            return FL_BAD_WITNESS;

        if (edge->kind == FL_PRECEDES)
            continue;

        if (cursor >= c->locus_count)
            return FL_BAD_WITNESS;

        lane = edge->kind == FL_ROUTE
            ? edge->destination
            : edge->source;

        status = fl_place(
            &occupied[lane],
            c->loci[cursor],
            a + 1u,
            b - 1u
        );

        if (status != FL_OK)
            return status;

        ++cursor;
    }

    for (i = 0; i < p->tail_count; ++i) {
        const fl_tail *tail = &p->tails[i];

        if (cursor >= c->locus_count)
            return FL_BAD_WITNESS;

        status = fl_place(
            &occupied[tail->lane],
            c->loci[cursor],
            (unsigned)c->ranks[tail->after] + 1u,
            FL_RANKS - 1u
        );

        if (status != FL_OK)
            return status;

        ++cursor;
    }

    return cursor == c->locus_count
        ? FL_OK
        : FL_BAD_WITNESS;
}
