/*
 * Included by the existing RuntimeCore coordinator.
 * No independent owner or resource authority.
 */

#include "harp_retirement_headroom.h"

typedef struct {
    uint32_t reclaimed;
    uint32_t remaining;
    uint32_t complete;
    uint32_t reserved;
} ct_harp_retirement_metrics;

/*
 * Continuation is authenticated against the live
 * RuntimeCore coordinate and the original lineage.
 *
 * Generation/evidence progress is allowed, but
 * regression and same-generation root changes
 * are forbidden.
 */
static int ct_harp_retirement_lineage(
    const hau_state *state,
    const eve_coordinate *actual
)
{
    if(!state || !actual)
        return CT_INVALID;

    if(state->active!=1 ||
       state->reserved!=HRT_RESERVED_RETIRING)
        return HRT_STATE;

    const eve_coordinate *before=
        &state->coordinate;

    if(state->view.owner!=actual->store_instance ||
       before->store_instance!=actual->store_instance)
        return HAU_FOREIGN;

    if(before->session.instance!=
       actual->session.instance ||
       memcmp(
           before->session.session,
           actual->session.session,32
       )!=0)
        return HAU_SESSION;

    if(actual->session.generation<
       before->session.generation ||
       actual->revision<before->revision)
        return HAU_EVIDENCE_STALE;

    if(actual->session.generation==
       before->session.generation &&
       memcmp(
           actual->session.state_root,
           before->session.state_root,32
       )!=0)
        return HAU_EVIDENCE_STALE;

    return 0;
}

/*
 * Enter retirement without changing physical
 * residency. Empty contexts become inactive
 * immediately.
 */
int ct_harp_retire_begin(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot
)
{
    if(!r || !expected || !snapshot)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);

    if(rc)return rc;

    eve_coordinate actual;

    rc=ct_coordinate(r,&actual);

    if(rc)return rc;

    gdc_stats stats;

    rc=gdc_inspect(
        r->context_directory,&stats
    );

    if(rc)return rc;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    hau_state before=r->harp_authority;

    rc=hau_synchronize(
        &before,&actual,stats.revision
    );

    if(rc)return rc;

    hau_state next;

    rc=hrt_begin(
        &before,&actual,stats.revision,
        snapshot,stats.resident_pages,&next
    );

    if(rc)return rc;

    /*
     * Logical retirement immediately revokes
     * recurrent access, independently of the
     * remaining physical retirement suffix.
     */
    if(rl_prepare_retire(
        &r->recurrent)!=RL_OK)
        return CT_INVARIANT;


    rc=hrt_headroom(
        before.view.revision,
        stats.revision,
        stats.resident_pages
    );

    if(rc)return rc;

    rc=tb_charge(
        r,
        (ct_turn_budget){
            .v={[TB_READS]=1}
        }
    );

    if(rc)return rc;

    r->harp_authority=next;
    rl_publish_retire(&r->recurrent);

    return 0;
}

/*
 * Execute one bounded descending physical suffix.
 *
 * Directory publication is the sole effectful
 * operation. Authority and metrics are published
 * only after it succeeds.
 */
int ct_harp_retire_step(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint32_t quantum,
    ct_harp_retirement_metrics *out
)
{
    if(!r || !expected || !out ||
       !quantum || quantum>HRT_MAX_QUANTUM)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);

    if(rc)return rc;

    eve_coordinate actual;

    rc=ct_coordinate(r,&actual);

    if(rc)return rc;

    const hau_state *before=
        &r->harp_authority;

    rc=ct_harp_retirement_lineage(
        before,&actual
    );

    if(rc)return rc;

    gdc_stats stats;

    rc=gdc_inspect(
        r->context_directory,&stats
    );

    if(rc)return rc;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    hrt_plan plan;

    if(r->recurrent.binding.active)
        return CT_INVARIANT;

    rc=hrt_prepare(
        before,stats.revision,
        stats.resident_pages,
        quantum,&plan
    );

    if(rc)return rc;

    gdc_owned_change changes[
        HRT_MAX_QUANTUM
    ];

    /*
     * The selected interval is a descending
     * suffix, but the batch itself is sorted
     * in ascending physical-page order.
     */
    for(uint32_t i=0;i<plan.count;++i) {
        changes[i]=(gdc_owned_change){
            .page=plan.first+i,
            .operation=GDC_OWNED_RETIRE,
            .bytes=NULL,
            .length=0
        };
    }

    if(!plan.complete)
        plan.next.coordinate=actual;

    const ct_harp_retirement_metrics metrics={
        .reclaimed=plan.count,
        .remaining=plan.remaining,
        .complete=plan.complete,
        .reserved=0
    };

    rc=ct_context_apply_owned_internal(
        r,&actual,stats.revision,
        changes,plan.count
    );

    if(rc)return rc;

    /*
     * No fallible operation follows successful
     * physical publication.
     */
    r->harp_authority=plan.next;
    *out=metrics;

    return 0;
}
