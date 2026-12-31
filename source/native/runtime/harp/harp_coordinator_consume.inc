/*
 * Authenticated HARP consumption.
 *
 * All address translation derives from the current
 * owner-issued snapshot.
 *
 * No directory mutation or persistent cache.
 */

typedef struct {
    ct_runtime *owner;
    eve_coordinate coordinate;
} ct_harp_consume_context;

static int ct_harp_consume_page(
    void *opaque,
    unsigned layout,
    uint64_t slot,
    hp_page *out)
{
    ct_harp_consume_context *context=opaque;

    if(!context || !context->owner || !out)
        return CT_INVALID;

    if(layout!=HPK_ALIGNED || slot>=HA_MAX_SLOTS)
        return CT_INVALID;

    ct_runtime *r=context->owner;

    int rc=ct_context_guard(
        r,&context->coordinate
    );

    if(rc)return rc;

    /*
     * Aligned packing: 28 encoded logical pages
     * per 1024-byte physical page.
     *
     * Every encoded page is exactly 36 bytes.
     * No fragment crosses a physical boundary.
     */
    uint64_t physical=slot/28u;
    uint64_t offset=(slot%28u)*HP_BYTES;
    uint64_t address=physical*1024u+offset;

    if(address>=HP_CAPACITY ||
       HP_BYTES>HP_CAPACITY-address)
        return CT_INVARIANT;

    gdc_mapping mapping;

    rc=gdc_resolve_mapping(
        r->context_directory,
        (uint32_t)address,
        &mapping
    );

    /*
     * An authenticated resident logical address
     * must have physical backing.
     */
    if(rc==GDC_ABSENT)
        return CT_INVARIANT;

    if(rc)return rc;

    if(mapping.available<HP_BYTES)
        return CT_INVARIANT;

    /*
     * One admitted encoded-page read.
     * No separate mapping-resolution ledger charge:
     * the mapping never leaves this serialized call.
     */
    rc=ct_context_charge(r,HP_BYTES);

    if(rc)return rc;

    hp_page staged;

    rc=gdc_owned_copy(
        r->context_directory,
        &mapping,
        staged.bytes,
        HP_BYTES
    );

    if(rc)return rc;

    *out=staged;

    return 0;
}

int ct_harp_consume(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    const uint64_t *addresses,
    size_t count,
    unsigned mode,
    hp_window *out,
    size_t out_count,
    hb_metrics *metrics)
{
    if(!r || !expected || !snapshot ||
       !addresses || !out || !metrics ||
       !count || count>HB_LIMIT ||
       out_count<count ||
       (mode!=HB_INDEPENDENT && mode!=HB_DIRECT))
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

    /*
     * Synchronize a local descriptor only.
     * Refusal cannot publish an owner-state change.
     */
    hau_state before=r->harp_authority;

    rc=hau_synchronize(
        &before,&actual,stats.revision
    );

    if(rc)return rc;

    rc=hau_validate(
        &before,&actual,stats.revision,snapshot
    );

    if(rc)return rc;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    ha_ticket ticket={
        before.view.owner,
        before.view.revision
    };

    hb_request request[HB_LIMIT];

    /*
     * Translate the complete candidate set before
     * accepting any encoded-page read charges.
     */
    rc=ha_batch(
        &before.view,
        &ticket,
        addresses,
        count,
        request,
        HB_LIMIT
    );

    if(rc)return rc;

    ct_harp_consume_context context={
        .owner=r,
        .coordinate=actual
    };

    hb_execution execution={
        .context=&context,
        .read=ct_harp_consume_page
    };

    /*
     * The inherited executor stages every window
     * and publishes outputs only on complete success.
     */
    return hb_read_exec(
        &execution,
        HPK_ALIGNED,
        mode,
        request,
        count,
        out,
        out_count,
        metrics
    );
}
