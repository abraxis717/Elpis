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


/*
 * Owner-local observation primitive.
 *
 * Not an admitted external execution interface.
 * The caller must establish serialized ownership.
 * Recurrent compute is reserved by this function.
 *
 * Address provenance is established by successful
 * consumption inside this call, never by a retained
 * ticket or a prediction result.
 *
 * Ordinary ct_harp_consume remains read-only.
 */

int ct_harp_observe_one(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    uint64_t address,
    unsigned lane,
    unsigned cell,
    float retain,
    cr_metrics *metrics
);

_Static_assert(sizeof(cr_metrics)==12,"Rust observation metrics size");
_Static_assert(_Alignof(cr_metrics)==4,"Rust observation metrics alignment");
_Static_assert(offsetof(cr_metrics,eligible)==0,"Rust observation metrics eligible");
_Static_assert(offsetof(cr_metrics,reinforced)==2,"Rust observation metrics reinforced");
_Static_assert(offsetof(cr_metrics,numerical_reads)==4,"Rust observation metrics numerical_reads");
_Static_assert(offsetof(cr_metrics,binding_reads)==8,"Rust observation metrics binding_reads");

int ct_harp_observe_one(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    uint64_t address,
    unsigned lane,
    unsigned cell,
    float retain,
    cr_metrics *metrics)
{
    if(!r || !expected || !snapshot || !metrics)
        return CT_INVALID;

    if(lane>=RO_LANES || cell>=RO_KEYS)
        return CT_INVALID;

    if(retain!=0.0f &&
       retain!=0.5f &&
       retain!=1.0f)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);

    if(rc)return rc;

    /*
     * Lifecycle publication must already have
     * synchronized the recurrent owner view.
     */
    if(!r->harp_authority.active ||
       !r->recurrent.binding.active)
        return CT_INVARIANT;

    if(rb_view_status(
        &r->recurrent.binding,
        &r->harp_authority.view
    )!=RB_OK)
        return CT_INVARIANT;

    /*
     * Provisional observation admission tariff:
     * one episode, one bounded recurrent lane,
     * and the complete 30-edge/20-triangle census.
     *
     * Logical reservation units, not FLOPs.
     * HG_STEPS is not a per-call work tariff.
     */
    rc=tb_charge(
        r,(ct_turn_budget){.v={
            [TB_EPISODES]=1u,
            [TB_ROWS]=RO_KEYS,
            [TB_STEPS]=50u
        }}
    );

    if(rc)return rc;

    hp_window consumed;
    hb_metrics consumption;

    /*
     * This authenticates the complete snapshot,
     * translates the logical address, admits the
     * encoded-page read and consumes its backing.
     *
     * A refusal cannot reach recurrent mutation.
     */
    rc=ct_harp_consume(
        r,
        expected,
        snapshot,
        &address,
        1u,
        HB_INDEPENDENT,
        &consumed,
        1u,
        &consumption
    );

    if(rc)return rc;

    cr_event event={0};

    _Static_assert(
        RO_VALUES==16u,
        "Reference observation projection width"
    );

    _Static_assert(
        HP_WINDOW==HP_OVERLAP+HP_PAGE,
        "HARP window geometry"
    );

    event.observation.address=address;
    event.observation.lane=lane;
    event.observation.cell=cell;
    event.observation.retain=retain;
    event.observation.erase=0u;
    event.observation.write=1u;

    unsigned valid=0u;

    for(unsigned i=HP_OVERLAP;i<HP_WINDOW;i++){
        if(consumed.valid[i]>1u)
            return CT_INVARIANT;

        if(!consumed.valid[i])
            continue;

        const unsigned token=consumed.token[i];

        if(token>HP_TOKEN_MAX)
            return CT_INVARIANT;

        event.observation.value[token&15u]=1.0f;
        valid++;
    }

    if(!valid)
        return CT_INVARIANT;

    /*
     * No caller-supplied co-observed mask.
     * Only this consumed locus is authenticated.
     */
    event.co_observed.observed=
        (uint16_t)(1u<<lane);

    event.co_observed.address[lane]=
        (uint8_t)cell;

    event.association_retain=1.0f;

    cr_metrics staged={0};

    /*
     * Existing recurrent transaction owns all
     * numerical rollback and association staging.
     *
     * Previously admitted physical read charges
     * are not refunded on numerical refusal.
     */
    rc=cr_observe(
        &r->recurrent,
        &r->harp_authority.view,
        &event,
        &staged
    );

    if(rc!=CR_OK)return rc;

    *metrics=staged;

    return 0;
}


/*
 * R5C3D1: authenticated multi-anchor observation.
 *
 * The first locus is the sole numerical write target.
 * Remaining loci must already resolve to the exact
 * requested resident HARP addresses.
 *
 * All loci are consumed against one authenticated
 * snapshot before recurrent mutation is permitted.
 *
 * No caller-supplied numerical vector or evidence mask.
 * No new owner, allocation or retained state.
 */

typedef struct {
    uint64_t address;
    uint32_t lane;
    uint32_t cell;
} ct_harp_observation_locus;

_Static_assert(
    sizeof(ct_harp_observation_locus)==16u,
    "Observation locus ABI"
);

_Static_assert(
    _Alignof(ct_harp_observation_locus)==8u,
    "Observation locus alignment"
);

_Static_assert(
    offsetof(ct_harp_observation_locus,address)==0u &&
    offsetof(ct_harp_observation_locus,lane)==8u &&
    offsetof(ct_harp_observation_locus,cell)==12u,
    "Observation locus offsets"
);

_Static_assert(
    RO_LANES==12u && RO_KEYS==60u &&
    RO_VALUES==16u,
    "Bounded observation geometry"
);

_Static_assert(
    HG_M==50u,
    "Association census tariff"
);

int ct_harp_observe_many(
    ct_runtime *,
    const eve_coordinate *,
    const hau_snapshot *,
    const ct_harp_observation_locus *,
    size_t,
    float,
    cr_metrics *
);

int ct_harp_observe_many(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    const ct_harp_observation_locus *loci,
    size_t count,
    float retain,
    cr_metrics *metrics)
{
    if(!r || !expected || !snapshot ||
       !loci || !metrics)
        return CT_INVALID;

    if(!count || count>RO_LANES)
        return CT_INVALID;

    if(retain!=0.0f &&
       retain!=0.5f &&
       retain!=1.0f)
        return CT_INVALID;

    /*
     * Preserve the qualified single-anchor behavior.
     */
    if(count==1u)
        return ct_harp_observe_one(
            r,expected,snapshot,
            loci[0].address,
            loci[0].lane,
            loci[0].cell,
            retain,metrics
        );

    ct_harp_observation_locus staged_loci[RO_LANES];

    memcpy(
        staged_loci,loci,
        count*sizeof(staged_loci[0])
    );

    uint64_t addresses[RO_LANES];
    uint16_t observed=0u;

    /*
     * Validate the complete bounded request.
     * Each anchor can participate at most once.
     * Distinct anchors may refer to the same page.
     */
    for(size_t i=0;i<count;i++){
        const ct_harp_observation_locus *q=
            &staged_loci[i];

        if(q->lane>=RO_LANES ||
           q->cell>=RO_KEYS)
            return CT_INVALID;

        const uint16_t bit=
            (uint16_t)(1u<<q->lane);

        if(observed&bit)
            return CT_INVALID;

        observed|=bit;
        addresses[i]=q->address;
    }

    int rc=ct_context_guard(r,expected);

    if(rc)return rc;

    if(!r->harp_authority.active ||
       !r->recurrent.binding.active)
        return CT_INVARIANT;

    if(rb_view_status(
        &r->recurrent.binding,
        &r->harp_authority.view
    )!=RB_OK)
        return CT_INVARIANT;

    /*
     * Reserve bounded work before inspecting
     * supporting bindings or reading payloads.
     *
     * One target observation, count recurrent
     * lanes, one complete association census.
     *
     * Logical admission units, not FLOPs.
     */
    rc=tb_charge(
        r,(ct_turn_budget){.v={
            [TB_EPISODES]=1u,
            [TB_ROWS]=count*RO_KEYS,
            [TB_STEPS]=HG_M
        }}
    );

    if(rc)return rc;

    /*
     * Supporting loci cannot create new bindings.
     * They must already identify the exact requested
     * resident context address.
     */
    for(size_t i=1;i<count;i++){
        const ct_harp_observation_locus *q=
            &staged_loci[i];

        rb_result resolved;

        rc=rb_resolve(
            &r->recurrent.binding,
            &r->harp_authority.view,
            q->lane,q->cell,&resolved
        );

        if(rc!=RB_OK)
            return CT_INVARIANT;

        if(resolved.address!=q->address)
            return CT_INVARIANT;
    }

    hp_window windows[RO_LANES];
    hb_metrics consumption;

    rc=ct_harp_consume(
        r,expected,snapshot,
        addresses,count,
        HB_INDEPENDENT,
        windows,count,
        &consumption
    );

    if(rc)return rc;

    cr_event event={0};

    event.observation.address=
        staged_loci[0].address;

    event.observation.lane=
        staged_loci[0].lane;

    event.observation.cell=
        staged_loci[0].cell;

    event.observation.retain=retain;
    event.observation.erase=0u;
    event.observation.write=1u;

    /*
     * Every supporting window must be authenticated
     * and contain valid current-page evidence.
     *
     * Only the target window contributes a new
     * numerical vector. Supporting activations
     * come from their existing retained ERSA cells.
     */
    for(size_t n=0;n<count;n++){
        unsigned valid=0u;

        for(unsigned i=HP_OVERLAP;i<HP_WINDOW;i++){
            if(windows[n].valid[i]>1u)
                return CT_INVARIANT;

            if(!windows[n].valid[i])
                continue;

            const unsigned token=
                windows[n].token[i];

            if(token>HP_TOKEN_MAX)
                return CT_INVARIANT;

            if(n==0u)
                event.observation.value[token&15u]=1.0f;

            ++valid;
        }

        if(!valid)
            return CT_INVARIANT;

        const unsigned lane=staged_loci[n].lane;

        event.co_observed.observed|=
            (uint16_t)(1u<<lane);

        event.co_observed.address[lane]=
            (uint8_t)staged_loci[n].cell;
    }

    if(event.co_observed.observed!=observed)
        return CT_INVARIANT;

    event.association_retain=1.0f;

    /*
     * Existing sparse transaction remains the
     * sole numerical mutation and association
     * publication authority.
     */
    cr_metrics result={0};

    rc=cr_observe(
        &r->recurrent,
        &r->harp_authority.view,
        &event,&result
    );

    if(rc!=CR_OK)return rc;

    *metrics=result;

    return 0;
}


/*
 * Authenticated read-only recurrent prediction.
 *
 * The enclosing RuntimeCore retains serialization,
 * coordinate authentication and turn admission.
 *
 * No context payload is consumed here. Candidate
 * addresses remain advisory and must subsequently
 * pass the ordinary authenticated HARP read path.
 */
_Static_assert(CP_N == 12, "prediction anchor count");
_Static_assert(CP_K == 60, "prediction cell count");
_Static_assert(HG_M == 50, "prediction incidence count");
_Static_assert(sizeof(cp_query) == 14, "prediction query ABI");
_Static_assert(sizeof(rp_result) == 816, "prediction result ABI");

int ct_harp_predict(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    const cp_query *query,
    rp_result *out
);

int ct_harp_predict(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    const cp_query *query,
    rp_result *out)
{
    if (!r || !expected || !snapshot || !query || !out)
        return CT_INVALID;

    /*
     * Copy the bounded query before admission.
     * Unobserved cells are deliberately ignored.
     */
    const cp_query request = *query;

    if (request.observed & 0xf000u)
        return CT_INVALID;

    unsigned observed_count = 0;

    for (unsigned l = 0; l < CP_N; ++l) {
        if (!(request.observed & (1u << l)))
            continue;

        if (request.address[l] >= CP_K)
            return CT_INVALID;

        ++observed_count;
    }

    int rc = ct_context_guard(r, expected);
    if (rc)
        return rc;

    eve_coordinate actual;

    rc = ct_coordinate(r, &actual);
    if (rc)
        return rc;

    gdc_stats stats;

    rc = gdc_inspect(r->context_directory, &stats);
    if (rc)
        return rc;

    if (stats.page_bytes != 1024u)
        return CT_INVARIANT;

    /*
     * Authenticate against a local synchronized
     * descriptor. Never publish descriptor changes
     * from the prediction path.
     */
    hau_state before = r->harp_authority;

    rc = hau_synchronize(
        &before, &actual, stats.revision
    );
    if (rc)
        return rc;

    rc = hau_validate(
        &before, &actual, stats.revision, snapshot
    );
    if (rc)
        return rc;

    /*
     * Conservative logical computational reservation.
     * Two associative passes, each over HG_M incidences.
     * No physical context-read or byte-copy charge.
     *
     * Accepted reservations remain charged if a
     * subsequent numerical or binding gate refuses.
     */
    rc = tb_charge(
        r,
        (ct_turn_budget){
            .v = {
                [TB_EPISODES] = 1,
                [TB_ROWS] = (uint64_t)observed_count * CP_K,
                [TB_STEPS] = 2u * HG_M
            }
        }
    );

    if (rc)
        return rc;

    /*
     * rp_predict is the sole numerical and candidate
     * construction authority. Its result is staged
     * internally and published only on success.
     */
    return rp_predict(
        &r->recurrent,
        &before.view,
        &request,
        out
    );
}
