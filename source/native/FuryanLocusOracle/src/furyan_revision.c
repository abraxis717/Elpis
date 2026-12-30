#include "elpis/furyan_revision.h"

#include <stddef.h>

_Static_assert(
    GM_PORT_COUNT == 60u,
    "physical port capacity"
);

_Static_assert(
    FL_MAX_OPERATIONS == GM_PORT_COUNT,
    "injective operation binding"
);

static int same_coordinate(
    const fl_revision_coordinate *a,
    const fl_revision_coordinate *b
)
{
    return
        a->owner_instance == b->owner_instance &&
        a->committed_revision == b->committed_revision &&
        a->resource_revision == b->resource_revision &&
        a->geometry_generation == b->geometry_generation;
}

fl_admission_status fl_snapshot_validate(
    const fl_resource_snapshot *s
)
{
    unsigned i;

    if (!s ||
        s->coordinate.owner_instance == 0u ||
        s->coordinate.geometry_generation == 0u)
        return FL_ADMISSION_INVALID;

    for (i=0;i<GM_PORT_COUNT;++i) {
        if ((s->unavailable[i] &
             FL_PHYSICAL_RANK_MASK) != s->unavailable[i])
            return FL_ADMISSION_INVALID;
    }

    return FL_ADMISSION_VALID;
}

static fl_admission_status check_witness(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_certificate *c,
    const fl_resource_snapshot *s
)
{
    unsigned i;

    if (!g || !p || !b || !c)
        return FL_ADMISSION_INVALID;

    if (fl_snapshot_validate(s)!=FL_ADMISSION_VALID)
        return FL_ADMISSION_INVALID;

    if (fl_binding_validate(g,p,b)!=FL_OK)
        return FL_ADMISSION_INVALID;

    if (fl_verify(p,c)!=FL_OK)
        return FL_ADMISSION_BAD_WITNESS;

    /*
     * Check operation ranks against the borrowed
     * physical resource availability.
     */

    for (i=0;i<p->operation_count;++i) {
        unsigned port=b->port_index[i];
        unsigned rank=c->ranks[i];
        uint16_t bit;

        if (port>=GM_PORT_COUNT ||
            rank>=FL_PHYSICAL_RANKS)
            return FL_ADMISSION_BAD_WITNESS;

        bit=(uint16_t)(UINT16_C(1)<<rank);

        if ((s->unavailable[port]&bit)!=0u)
            return FL_ADMISSION_CONFLICT;
    }

    /*
     * Check all certificate loci as well.
     * Exact field projection is supplied below from
     * the qualified verifier representation.
     */


    {
        unsigned locus=0;

        for (i=0;i<p->edge_count;++i) {
            unsigned lane;
            unsigned port;
            unsigned rank;

            if (p->edges[i].kind==FL_PRECEDES)
                continue;

            lane=p->edges[i].kind==FL_ROUTE
                ? p->edges[i].destination
                : p->edges[i].source;

            if (locus>=FL_MAX_LOCI ||
                lane>=p->operation_count)
                return FL_ADMISSION_BAD_WITNESS;

            port=b->port_index[lane];
            rank=c->loci[locus++];

            if (rank>=FL_PHYSICAL_RANKS)
                return FL_ADMISSION_BAD_WITNESS;

            if ((s->unavailable[port]&
                 (UINT16_C(1)<<rank))!=0u)
                return FL_ADMISSION_CONFLICT;
        }

        for (i=0;i<p->tail_count;++i) {
            unsigned lane=p->tails[i].lane;
            unsigned port;
            unsigned rank;

            if (locus>=FL_MAX_LOCI ||
                lane>=p->operation_count)
                return FL_ADMISSION_BAD_WITNESS;

            port=b->port_index[lane];
            rank=c->loci[locus++];

            if (rank>=FL_PHYSICAL_RANKS)
                return FL_ADMISSION_BAD_WITNESS;

            if ((s->unavailable[port]&
                 (UINT16_C(1)<<rank))!=0u)
                return FL_ADMISSION_CONFLICT;
        }
    }


    return FL_ADMISSION_VALID;
}

fl_admission_status fl_revision_prepare(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_certificate *c,
    const fl_resource_snapshot *s,
    fl_revision_certificate *out
)
{
    fl_revision_certificate next={0};
    fl_admission_status status;

    if (!out)
        return FL_ADMISSION_INVALID;

    status=check_witness(g,p,b,c,s);

    if (status!=FL_ADMISSION_VALID)
        return status;

    next.abi=FL_REVISION_ABI;
    next.problem=*p;
    next.binding=*b;
    next.certificate=*c;
    next.snapshot=*s;

    *out=next;

    return FL_ADMISSION_VALID;
}

fl_admission_status fl_revision_validate(
    const gd_index *g,
    const fl_revision_certificate *p,
    const fl_resource_snapshot *current
)
{
    unsigned i;

    if (!g || !p ||
        p->abi!=FL_REVISION_ABI ||
        fl_snapshot_validate(current)!=FL_ADMISSION_VALID ||
        fl_snapshot_validate(&p->snapshot)!=FL_ADMISSION_VALID)
        return FL_ADMISSION_INVALID;

    if (!same_coordinate(
            &p->snapshot.coordinate,
            &current->coordinate))
        return FL_ADMISSION_STALE;

    /*
     * Detect changed occupancy even if a defective
     * caller failed to advance its resource revision.
     */

    for (i=0;i<GM_PORT_COUNT;++i) {
        if (p->snapshot.unavailable[i]!=
            current->unavailable[i])
            return FL_ADMISSION_STALE;
    }

    return check_witness(
        g,&p->problem,&p->binding,
        &p->certificate,current
    );
}

fl_admission_status fl_rotate_snapshot(
    const gm_a5_action *a,
    const fl_resource_snapshot *s,
    uint32_t element,
    fl_resource_snapshot *out
)
{
    fl_resource_snapshot next={0};
    uint64_t seen=0;
    unsigned i;

    if (!a || !out ||
        element>=GM_A5_ORDER ||
        fl_snapshot_validate(s)!=FL_ADMISSION_VALID)
        return FL_ADMISSION_INVALID;

    next.coordinate=s->coordinate;

    for (i=0;i<GM_PORT_COUNT;++i) {
        uint32_t image;
        uint64_t bit;

        if (gm_a5_apply(a,element,i,&image)!=GM_OK)
            return FL_ADMISSION_INVALID;

        bit=UINT64_C(1)<<image;

        if ((seen&bit)!=0u)
            return FL_ADMISSION_INVALID;

        seen|=bit;
        next.unavailable[image]=s->unavailable[i];
    }

    *out=next;

    return FL_ADMISSION_VALID;
}


fl_status fl_revision_resolve(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_resource_snapshot *snapshot,
    uint64_t fuel,
    fl_revision_certificate *out,
    fl_statistics *statistics
)
{
    uint16_t unavailable[FL_MAX_OPERATIONS] = {0};
    fl_certificate candidate;
    fl_status status;
    unsigned i;

    if (!g || !p || !b || !snapshot ||
        !out || !statistics)
        return FL_INVALID;

    status = fl_validate(p);

    if (status != FL_OK)
        return status;

    if (fl_snapshot_validate(snapshot)
        != FL_ADMISSION_VALID)
        return FL_INVALID;

    if (fl_binding_validate(g,p,b) != FL_OK)
        return FL_INVALID;

    for (i=0;i<p->operation_count;++i)
        unavailable[i] =
            snapshot->unavailable[b->port_index[i]];

    status = fl_resolve_masked(
        p,unavailable,fuel,&candidate,statistics
    );

    if (status != FL_OK)
        return status;

    if (fl_revision_prepare(
        g,p,b,&candidate,snapshot,out
    ) != FL_ADMISSION_VALID)
        return FL_INVALID;

    return FL_OK;
}
