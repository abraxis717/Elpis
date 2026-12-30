/*
 * Included exclusively by the owning coordinator TU.
 *
 * No independent owner, heap allocation, session,
 * transaction or geometry instance.
 */

#include "elpis/furyan_owner.h"

static void fl_owner_lineage_read(
    const ct_governor_observation *o,
    fl_owner_lineage *out
)
{
    fl_owner_lineage next={0};

    memcpy(next.session,o->coordinate.session.session,32);
    next.instance=o->coordinate.session.instance;
    next.generation=o->coordinate.session.generation;

    memcpy(
        next.state_root,
        o->coordinate.session.state_root,
        32
    );

    next.store_instance=o->coordinate.store_instance;
    next.revision=o->coordinate.revision;
    next.admission_revision=o->admission_revision;

    *out=next;
}

static int fl_owner_lineage_equal(
    const fl_owner_lineage *a,
    const fl_owner_lineage *b
)
{
    return
        !memcmp(a->session,b->session,32) &&
        a->instance==b->instance &&
        a->generation==b->generation &&
        !memcmp(a->state_root,b->state_root,32) &&
        a->store_instance==b->store_instance &&
        a->revision==b->revision &&
        a->admission_revision==b->admission_revision;
}

/*
 * Current scope:
 *
 * The owner has no independent Furyan reservation
 * scheduler. Consequently, the physical rank domain
 * represents an isolated proposed schedule, not
 * globally available hardware resources.
 *
 * An existing transaction excludes the entire domain.
 * No synthetic committed occupancy is asserted.
 */

static int fl_owner_sample(
    ct_runtime *r,
    fl_owner_lineage *lineage,
    fl_resource_snapshot *snapshot
)
{
    ct_governor_observation actual;
    fl_resource_snapshot next={0};
    int status;

    if(!r||!lineage||!snapshot)
        return CT_INVALID;

    status=ct_governor_observe(r,&actual);

    if(status)
        return status;

    if(actual.poisoned)
        return CT_POISONED;

    if(actual.transaction)
        return CT_BUSY;

    if(!actual.turn_open)
        return CT_AUTHORITY;

    fl_owner_lineage_read(&actual,lineage);

    next.coordinate.owner_instance=
        actual.coordinate.store_instance;

    next.coordinate.committed_revision=
        actual.coordinate.revision;

    next.coordinate.resource_revision=
        actual.admission_revision;

    /*
     * Geometry is immutable for this owner incarnation.
     * Full owner lineage is checked independently.
     */
    next.coordinate.geometry_generation=1u;

    if(fl_snapshot_validate(&next)!=FL_ADMISSION_VALID)
        return CT_INVARIANT;

    *snapshot=next;

    return 0;
}

int ct_furyan_prepare(
    ct_runtime *r,
    const fl_problem *problem,
    const fl_port_binding *binding,
    const fl_certificate *certificate,
    fl_owner_certificate *out
)
{
    fl_owner_certificate next={0};
    fl_resource_snapshot snapshot;
    fl_admission_status status;
    int rc;

    if(!r||!problem||!binding||!certificate||!out)
        return CT_INVALID;

    rc=fl_owner_sample(
        r,&next.lineage,&snapshot
    );

    if(rc)
        return rc;

    rc=tb_charge(
        r,(ct_turn_budget){.v={[TB_READS]=1}}
    );

    if(rc)
        return rc;

    status=fl_revision_prepare(
        r->index,
        problem,binding,certificate,
        &snapshot,&next.witness
    );

    if(status!=FL_ADMISSION_VALID)
        return CT_AUTHORITY;

    *out=next;

    return 0;
}

int ct_furyan_validate(
    ct_runtime *r,
    const fl_owner_certificate *proposal
)
{
    fl_owner_lineage actual;
    fl_resource_snapshot snapshot;
    fl_admission_status status;
    int rc;

    if(!r||!proposal)
        return CT_INVALID;

    rc=fl_owner_sample(r,&actual,&snapshot);

    if(rc)
        return rc;

    if(!fl_owner_lineage_equal(
            &actual,&proposal->lineage))
        return CT_STALE;

    rc=tb_charge(
        r,(ct_turn_budget){.v={[TB_READS]=1}}
    );

    if(rc)
        return rc;

    status=fl_revision_validate(
        r->index,&proposal->witness,&snapshot
    );

    if(status==FL_ADMISSION_STALE)
        return CT_STALE;

    if(status!=FL_ADMISSION_VALID)
        return CT_AUTHORITY;

    return 0;
}

/*
 * Initial effectful contract:
 *
 * Exactly one operation, no relational demands,
 * rank zero, one directed physical arc.
 *
 * The certificate constrains the physical action.
 * Numerical execution remains subject to existing
 * H_ECS and RuntimeCore admission.
 *
 * No claim of multi-operation scheduling support.
 */

static int fl_owner_single_arc(
    const gd_index *geometry,
    const fl_owner_certificate *proposal,
    uint32_t arc
)
{
    fl_physical_operation operation;
    const fl_revision_certificate *w;

    if(!geometry||!proposal)
        return CT_INVALID;

    w=&proposal->witness;

    if(w->problem.operation_count!=1u||
       w->problem.edge_count!=0u||
       w->problem.tail_count!=0u||
       w->certificate.ranks[0]!=0u)
        return CT_AUTHORITY;

    if(fl_bound_operation(
        geometry,
        &w->problem,
        &w->binding,
        &w->certificate,
        0u,
        &operation
    )!=FL_OK)
        return CT_AUTHORITY;

    if(operation.port.arc!=arc)
        return CT_AUTHORITY;

    return 0;
}

/*
 * Must be called under the existing exclusive
 * RuntimeCore owner boundary.
 *
 * No release or reacquisition of owner authority
 * between validation and native transaction admission.
 */

int ct_furyan_begin_single_arc(
    ct_runtime *r,
    const fl_owner_certificate *proposal,
    const uint32_t *codes,
    uint32_t count,
    uint32_t arc,
    uint32_t seed,
    gsc_limits limits,
    uint32_t mode,
    uint32_t expected_op,
    const eve_key *keys,
    const eve_locator *locators,
    uint32_t initial_sheet,
    uint64_t *token_out,
    gsc_stats *stats_out
)
{
    ct_governor_observation authority;
    int rc;

    if(!r||!proposal||!codes||
       !keys||!locators||
       !token_out||!stats_out||
       count!=2u)
        return CT_INVALID;

    rc=ct_furyan_validate(r,proposal);

    if(rc)
        return rc;

    rc=fl_owner_single_arc(
        r->index,proposal,arc
    );

    if(rc)
        return rc;

    /*
     * Sample after validation's ledger charge.
     * The downstream admission routine compares
     * the complete current governor observation.
     */

    rc=ct_governor_observe(r,&authority);

    if(rc)
        return rc;

    return gm_owner_begin_ordered_word(
        r,
        &authority,
        codes,
        count,
        &arc,
        1u,
        seed,
        limits,
        mode,
        1u,
        expected_op,
        keys,
        locators,
        initial_sheet,
        token_out,
        stats_out
    );
}

/*
 * Canonical single-port proposal.
 * No combinatorial search is needed for rank zero.
 * The existing revision verifier remains authoritative.
 */
int ct_furyan_prepare_single(
    ct_runtime *r,
    uint32_t port,
    fl_owner_certificate *out
)
{
    fl_problem problem={0};
    fl_port_binding binding={0};
    fl_certificate certificate={0};

    if(!r||!out||port>=60u)
        return CT_INVALID;

    problem.abi=FL_ABI_VERSION;
    problem.operation_count=1u;

    binding.abi=FL_GEOMETRY_ABI;
    binding.operation_count=1u;
    binding.port_index[0]=(uint8_t)port;

    certificate.abi=FL_ABI_VERSION;
    certificate.operation_count=1u;
    certificate.ranks[0]=0u;

    return ct_furyan_prepare(
        r,&problem,&binding,&certificate,out
    );
}

_Static_assert(
    sizeof(fl_owner_certificate)==3776u,
    "Furyan owner certificate ABI size"
);

_Static_assert(
    _Alignof(fl_owner_certificate)==8u,
    "Furyan owner certificate ABI alignment"
);


/*
 * Resolve an isolated schedule under exclusive owner
 * serialization. No reservation of physical rank slots.
 *
 * Search fuel is reserved from the existing visit budget.
 * Reservation is conservative and is never refunded.
 *
 * Successful resolution publishes only an advisory
 * certificate. Existing execution admission is unchanged.
 */
int ct_furyan_resolve(
    ct_runtime *r,
    const fl_problem *problem,
    const fl_port_binding *binding,
    uint64_t fuel,
    fl_owner_certificate *out
)
{
    fl_owner_certificate next={0};
    fl_resource_snapshot snapshot;
    fl_statistics statistics;
    fl_status status;
    int rc;

    if(!r||!problem||!binding||!out)
        return CT_INVALID;

    rc=fl_owner_sample(
        r,&next.lineage,&snapshot
    );

    if(rc)
        return rc;

    if(fl_validate(problem)!=FL_OK)
        return CT_INVALID;

    if(fl_binding_validate(
        r->index,problem,binding
    )!=FL_OK)
        return CT_INVALID;

    if(fuel==0u)
        return CT_FUEL;

    /*
     * tb_charge validates every dimension before
     * modifying any ledger counter.
     */
    rc=tb_charge(r,(ct_turn_budget){
        .v={
            [TB_READS]=1u,
            [TB_VISITS]=fuel
        }
    });

    if(rc)
        return rc;

    status=fl_revision_resolve(
        r->index,problem,binding,&snapshot,
        fuel,&next.witness,&statistics
    );

    if(status==FL_INDETERMINATE)
        return CT_FUEL;

    if(status==FL_UNSAT)
        return CT_AUTHORITY;

    if(status!=FL_OK)
        return CT_INVARIANT;

    if(statistics.fuel_used>fuel)
        return CT_INVARIANT;

    *out=next;
    return 0;
}

int ct_furyan_resolve_single(
    ct_runtime *r,
    uint32_t port,
    uint64_t fuel,
    fl_owner_certificate *out
)
{
    fl_problem problem={0};
    fl_port_binding binding={0};

    if(!r||!out||port>=GM_PORT_COUNT)
        return CT_INVALID;

    problem.abi=FL_ABI_VERSION;
    problem.operation_count=1u;

    binding.abi=FL_GEOMETRY_ABI;
    binding.operation_count=1u;
    binding.port_index[0]=(uint8_t)port;

    return ct_furyan_resolve(
        r,&problem,&binding,fuel,out
    );
}


/*
 * Resolve the exact directed arc selected by the
 * existing governor. Non-port arcs are refused.
 *
 * No independent geometric mapping or fallback.
 */
int ct_furyan_resolve_arc(
    ct_runtime *r,
    uint32_t arc,
    uint64_t fuel,
    fl_owner_certificate *out
)
{
    fl_owner_lineage lineage;
    fl_resource_snapshot snapshot;
    gm_physical_port physical;
    uint32_t port;
    int rc;

    if(!r||!out)
        return CT_INVALID;

    rc=fl_owner_sample(
        r,&lineage,&snapshot
    );

    if(rc)
        return rc;

    /*
     * Port lookup uses the existing canonical geometry.
     * Charge the lookup independently of search fuel.
     */
    rc=tb_charge(r,(ct_turn_budget){
        .v={[TB_READS]=1u}
    });

    if(rc)
        return rc;

    if(gm_port_from_arc(
        r->index,arc,&physical
    )!=0)
        return CT_AUTHORITY;

    if(gm_port_encode(
        physical.key,&port
    )!=0)
        return CT_INVARIANT;

    if(physical.arc!=arc)
        return CT_INVARIANT;

    return ct_furyan_resolve_single(
        r,port,fuel,out
    );
}
