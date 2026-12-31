
/*
 * Coordinator-private HARP ingress adapter.
 *
 * The existing RuntimeCore serialization contract
 * remains mandatory. Callbacks are synchronous and
 * borrowed only for the duration of one operation.
 */

typedef struct {
    ct_runtime *owner;
    eve_coordinate coordinate;
    const hau_state *before;
    uint64_t expected_revision;
    uint32_t applied;
} ct_harp_ingress_context;

/*
 * Pinned and rolling slots share one directory.
 * The resident physical prefix covers the sealed
 * slots and the currently populated rolling slots.
 * Once rolling capacity is reached, replacement
 * preserves the complete resident slot interval.
 */
static int ct_harp_physical_required(
    const ha_view *view,
    uint32_t physical,
    int *out)
{
    if(!view || !out ||
       ha_validate(view)!=HA_OK)
        return CT_INVARIANT;

    const uint64_t first=
        (uint64_t)physical*28u;

    const uint64_t published=
        view->end-view->pinned;

    const uint64_t resident=
        view->pinned+
        (published<view->rolling
         ? published
         : view->rolling);

    *out=first<resident;

    return 0;
}

/*
 * This operation authenticates the physical
 * directory revision without allocating storage.
 */
static int ct_harp_ingress_inspect(
    void *opaque,
    gdc_stats *out)
{
    ct_harp_ingress_context *ctx=opaque;

    if(!ctx || !out)
        return CT_INVALID;

    int rc=ct_context_guard(
        ctx->owner,&ctx->coordinate);

    if(rc)return rc;

    gdc_stats stats;

    rc=gdc_inspect(
        ctx->owner->context_directory,&stats);

    if(rc)return rc;

    if(stats.revision!=ctx->expected_revision)
        return CT_STALE;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    *out=stats;

    return 0;
}

/*
 * Stage one physical page.
 *
 * The callback address is a physical byte
 * address, as required by hi_execution.
 */
static int ct_harp_ingress_read(
    void *opaque,
    uint32_t address,
    void *out,
    size_t length)
{
    ct_harp_ingress_context *ctx=opaque;

    if(!ctx || !out || !length ||
       address>=GDC_CAPACITY ||
       address%1024u)
        return CT_INVALID;

    size_t expected=GDC_CAPACITY-address;

    if(expected>1024u)
        expected=1024u;

    if(length!=expected)
        return CT_INVARIANT;

    ct_runtime *r=ctx->owner;

    int rc=ct_context_guard(
        r,&ctx->coordinate);

    if(rc)return rc;

    gdc_mapping mapping;

    rc=gdc_resolve_mapping(
        r->context_directory,
        address,&mapping);

    if(rc==GDC_ABSENT){

        int required=0;

        rc=ct_harp_physical_required(
            &ctx->before->view,
            address/1024u,&required);

        if(rc)return rc;

        if(required)
            return CT_INVARIANT;

        /*
         * Charge the lookup operation, but not
         * a physical payload read that did not
         * occur. Publication will charge its
         * actual preparation bytes separately.
         */
        rc=tb_charge(
            r,(ct_turn_budget){
                .v={[TB_READS]=1}
            });

        if(rc)return rc;

        memset(out,0,length);

        return 0;
    }

    if(rc)return rc;

    if(length>mapping.available)
        return CT_INVARIANT;

    rc=ct_context_charge(r,length);

    if(rc)return rc;

    return gdc_owned_copy(
        r->context_directory,
        &mapping,out,length);
}

/*
 * Exactly one publication is permitted.
 *
 * The generic private context publication
 * mechanism retains all residency and fuel
 * admission authority.
 */
static int ct_harp_ingress_apply(
    void *opaque,
    const gdc_owned_change *changes,
    size_t count,
    uint64_t expected_revision,
    size_t peak_extra_limit)
{
    ct_harp_ingress_context *ctx=opaque;

    if(!ctx || !changes ||
       !count || count>HI_MAX_PHYSICAL ||
       ctx->applied)
        return CT_INVARIANT;

    if(expected_revision!=ctx->expected_revision)
        return CT_STALE;

    /*
     * The caller does not supply an independent
     * memory ceiling. RuntimeCore owns it.
     */
    (void)peak_extra_limit;

    int rc=ct_context_apply_owned_internal(
        ctx->owner,
        &ctx->coordinate,
        expected_revision,
        changes,count);

    if(rc)return rc;

    ctx->applied=1;

    return 0;
}

/*
 * Authenticated owner-mediated HARP ingress.
 *
 * The successor state and all fallible authority
 * checks are prepared before physical publication.
 * After successful publication, only infallible
 * assignments remain.
 */
int ct_harp_append(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    const uint16_t *tokens,
    size_t count,
    hi_metrics *out)
{
    if(!r || !expected || !snapshot ||
       !tokens || !out ||
       !count || count>HI_MAX_TOKENS ||
       count%HA_PAGE)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);

    if(rc)return rc;

    eve_coordinate actual;

    rc=ct_coordinate(r,&actual);

    if(rc)return rc;

    gdc_stats stats;

    rc=gdc_inspect(
        r->context_directory,&stats);

    if(rc)return rc;

    hau_state before=r->harp_authority;

    rc=hau_synchronize(
        &before,&actual,stats.revision);

    if(rc)return rc;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    rc=hau_validate(
        &before,&actual,
        stats.revision,snapshot);

    if(rc)return rc;

    hau_state next;

    rc=hau_prepare_append(
        &before,&actual,
        stats.revision,snapshot,
        (uint32_t)(count/HA_PAGE),
        &next);

    if(rc)return rc;

    /*
     * Preserve the qualified ingress algorithm.
     * Its arithmetic descriptor is independently
     * advanced inside the existing implementation.
     */
    ha_view execution_view=before.view;

    ha_ticket ticket={
        before.view.owner,
        before.view.revision
    };

    ct_harp_ingress_context context={
        .owner=r,
        .coordinate=actual,
        .before=&before,
        .expected_revision=stats.revision,
        .applied=0
    };

    hi_execution execution={
        .context=&context,
        .inspect=ct_harp_ingress_inspect,
        .read=ct_harp_ingress_read,
        .apply=ct_harp_ingress_apply
    };

    hi_metrics metrics;

    /*
     * The authoritative successor was prepared
     * before entering the physical executor.
     * No recurrent validation may follow apply.
     */
    if(rl_prepare_sync(
        &r->recurrent,&next.view)!=RL_OK)
        return CT_INVARIANT;

    rc=hi_append_exec(
        &execution,
        &execution_view,
        &ticket,
        tokens,count,
        SIZE_MAX,
        &metrics);

    if(rc)return rc;

    /*
     * No additional fallible operations after
     * successful physical publication.
     *
     * Descriptor equivalence is a qualification
     * invariant, not a post-commit refusal path.
     */
    next.view=execution_view;

    r->harp_authority=next;
    rl_publish_sync(&r->recurrent,&next.view);

    *out=metrics;

    return 0;
}
