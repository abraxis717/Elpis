/* SPDX-License-Identifier: Apache-2.0
 * Private owning translation unit, replacing cgc_pool.c in this candidate only. */
#include "cgc_pool.c"
#include "shadow.h"
int ct_cgp_copy(cgp_pool *d,const cgp_pool *s){
    if(!d||!s||d==s||d->capacity!=s->capacity)return 0;
    memcpy(d,s,bytes(s->capacity));return 1;
}

#include <stdint.h>
#include <stddef.h>

/* Allocation-free CGC pool payload prediction. */
int ct_pool_payload_plan(uint32_t capacity,size_t *out)
{
    if(!out||!capacity||capacity>CGP_MAX_CAPACITY)
        return 0;

    /* Reuse the native pool's canonical layout function.
       Capacity is bounded by the constructor's own limit. */
    size_t result=bytes(capacity);

    if(result<sizeof(cgp_pool))return 0;

    *out=result;
    return 1;
}


/* Single-cell materialization; no pool-header copy. */

size_t ct_cell_image_bytes(void)
{
    return sizeof(cgr_cell);
}


int ct_cell_materialize(
    const cgp_pool *live,
    const cgp_handle *h,
    ct_cell_overlay *o)
{
    if(!live || !h || !o ||
       o->ready || !valid(live,h))
        return 0;

    const cgr_cell *src=&live->slots[h->slot].cell;

    if(src->active || src->revision==UINT64_MAX)
        return 0;

    memcpy(&o->cell,src,sizeof(*src));

    o->handle=*h;
    o->revision=src->revision;
    o->ready=1u;
    return 1;
}

static int overlay_valid(const ct_cell_overlay *o)
{
    return o && o->ready==1u;
}

cgr_status ct_cell_adapt(
    ct_cell_overlay *o,
    uint64_t observation,
    const double *x,
    const double *y)
{
    if(!overlay_valid(o))
        return CGR_STATE;

    cgr_cell *c=&o->cell;

    if(c->revision!=o->revision)
        return CGR_STATE;

    cgr_status rc=cgr_begin(c);
    if(rc)return rc;

    rc=cgr_observe(c,observation,x,y);
    if(rc)goto fail;

    for(unsigned i=0;i<CGR_STEPS;i++){
        rc=cgr_propose_update(c);
        if(rc)goto fail;

        rc=cgr_learn(c);
        if(rc)goto fail;
    }

    rc=cgr_consolidate(c);
    if(rc)goto fail;

    rc=cgr_reset_fast(c);
    if(rc)goto fail;

    rc=cgr_commit(c);
    if(rc)goto fail;

    return CGR_OK;

fail:
    if(c->active)
        (void)cgr_abort(c);

    return rc;
}

cgr_status ct_cell_inspect(
    const ct_cell_overlay *o,
    cgr_info *out)
{
    if(!overlay_valid(o))
        return CGR_STATE;

    return cgr_inspect(&o->cell,out);
}

cgr_status ct_cell_query(
    const ct_cell_overlay *o,
    cgr_bank bank,
    const double *x,
    size_t rows,
    double *out)
{
    if(!overlay_valid(o))
        return CGR_STATE;

    return cgr_query(&o->cell,bank,x,rows,out);
}

int ct_cell_publish_ready(
    const cgp_pool *live,
    const ct_cell_overlay *o)
{
    if(!live ||
       !overlay_valid(o) ||
       !valid(live,&o->handle) ||
       o->revision==UINT64_MAX)
        return 0;

    const cgr_cell *src=&o->cell;
    const cgr_cell *dst=
        &live->slots[o->handle.slot].cell;

    return !src->active &&
           !dst->active &&
           dst->revision==o->revision &&
           src->revision==o->revision+1u;
}

void ct_cell_publish(
    cgp_pool *live,
    const ct_cell_overlay *o)
{
    memcpy(
        &live->slots[o->handle.slot].cell,
        &o->cell,
        sizeof(cgr_cell)
    );
}

void ct_cell_discard(ct_cell_overlay *o)
{
    if(o){
        o->ready=0u;
        memset(&o->handle,0,sizeof(o->handle));
        o->revision=0u;
    }
}


/*
 * The live pool is immutable throughout preparation.
 * Publication requires successful readiness validation
 * under the same serialized transaction owner.
 */

static int enrollment_valid(
    const ct_enrollment_overlay *o)
{
    return o &&
           o->ready==1u &&
           o->entries &&
           o->live &&
           o->live->owner==o->owner &&
           o->live->epoch==o->epoch &&
           o->live->resident==o->resident &&
           o->count<=o->capacity &&
           o->resident<=o->live->capacity &&
           o->count<=o->live->capacity-o->resident;
}

int ct_enrollment_begin(
    ct_enrollment_overlay *o,
    const cgp_pool *live,
    ct_enrollment_entry *entries,
    uint32_t capacity)
{
    if(!o || o->ready || !live ||
       !entries || !capacity ||
       capacity>live->capacity ||
       live->resident>live->capacity)
        return 0;

    o->entries=entries;
    o->live=live;
    o->owner=live->owner;
    o->epoch=live->epoch;
    o->capacity=capacity;
    o->count=0;
    o->resident=live->resident;
    o->ready=1u;

    return 1;
}

cgr_status ct_enrollment_prepare(
    ct_enrollment_overlay *o,
    uint32_t key,
    const double *initial,
    cgp_handle *out)
{
    if(!enrollment_valid(o))
        return CGR_STATE;

    if(!initial || !out ||
       fegetround()!=FE_TONEAREST)
        return CGR_INVALID;

    for(size_t j=0;j<CGR_PARAMS;j++)
        if(!isfinite(initial[j]))
            return CGR_NONFINITE;

    const cgp_pool *p=o->live;


    /*
     * Committed occupancy is immutable during enrollment.
     * Reservations are strictly increasing in slot order.
     * The last reservation therefore supplies the cursor.
     */
    uint32_t cursor=0;

    if(o->count){
        uint32_t last=o->entries[o->count-1u].handle.slot;

        if(last>=p->capacity)
            return CGR_STATE;

        cursor=last+1u;
    }

    /*
     * Preserve duplicate-key refusal precedence,
     * including when no capacity remains.
     */
    for(uint32_t i=0;i<p->capacity;i++)
        if(p->slots[i].occupied &&
           p->slots[i].key==key)
            return CGR_STATE;

    for(uint32_t i=0;i<o->count;i++)
        if(o->entries[i].handle.key==key)
            return CGR_STATE;

    if(o->count==o->capacity)
        return CGR_LIMIT;

    uint32_t free_slot=p->capacity;

    for(uint32_t i=cursor;i<p->capacity;i++){

        const cgp_slot *slot=&p->slots[i];

        if(!slot->occupied &&
           slot->generation!=UINT64_MAX){
            free_slot=i;
            break;
        }
    }

    if(free_slot==p->capacity)
        return CGR_LIMIT;

    ct_enrollment_entry *entry=
        &o->entries[o->count];

    entry->handle=(cgp_handle){
        p->owner,
        p->epoch,
        p->slots[free_slot].generation+1u,
        free_slot,
        key
    };

    memcpy(
        entry->initial,
        initial,
        sizeof entry->initial
    );

    o->count++;
    *out=entry->handle;

    return CGR_OK;
}

cgr_status ct_enrollment_handle_of(
    const ct_enrollment_overlay *o,
    uint32_t key,
    cgp_handle *out)
{
    if(!out)
        return CGR_INVALID;

    if(!enrollment_valid(o))
        return CGR_STATE;

    for(uint32_t i=0;i<o->count;i++)
        if(o->entries[i].handle.key==key){
            *out=o->entries[i].handle;
            return CGR_OK;
        }

    return cgp_handle_of(o->live,key,out);
}

int ct_enrollment_publish_ready(
    const ct_enrollment_overlay *o)
{
    if(!enrollment_valid(o))
        return 0;

    const cgp_pool *p=o->live;

    for(uint32_t i=0;i<o->count;i++){

        const ct_enrollment_entry *entry=
            &o->entries[i];

        const cgp_handle *h=&entry->handle;

        if(h->owner!=p->owner ||
           h->epoch!=p->epoch ||
           h->slot>=p->capacity)
            return 0;

        const cgp_slot *s=&p->slots[h->slot];

        if(s->occupied ||
           s->generation==UINT64_MAX ||
           h->generation!=s->generation+1u)
            return 0;

        for(uint32_t j=0;j<i;j++)
            if(o->entries[j].handle.slot==h->slot ||
               o->entries[j].handle.key==h->key)
                return 0;

        for(uint32_t j=0;j<p->capacity;j++)
            if(p->slots[j].occupied &&
               p->slots[j].key==h->key)
                return 0;

        for(size_t j=0;j<CGR_PARAMS;j++)
            if(!isfinite(entry->initial[j]))
                return 0;
    }

    return 1;
}

/*
 * Private infallible publication.
 *
 * Caller must have validated readiness, exact pool
 * identity and authoritative evidence publication.
 */
void ct_enrollment_publish(
    cgp_pool *live,
    const ct_enrollment_overlay *o)
{
    for(uint32_t i=0;i<o->count;i++){

        const ct_enrollment_entry *entry=
            &o->entries[i];

        const cgp_handle *h=&entry->handle;

        cgp_slot *s=&live->slots[h->slot];

        memset(&s->cell,0,sizeof s->cell);

        memcpy(
            s->cell.initial,
            entry->initial,
            sizeof s->cell.initial
        );

        memcpy(
            s->cell.slow,
            entry->initial,
            sizeof s->cell.slow
        );

        memcpy(
            s->cell.fast,
            entry->initial,
            sizeof s->cell.fast
        );

        s->generation=h->generation;
        s->key=h->key;
        s->occupied=1u;

        live->resident++;
    }
}

void ct_enrollment_discard(
    ct_enrollment_overlay *o)
{
    if(o)
        memset(o,0,sizeof(*o));
}

size_t ct_enrollment_entry_bytes(void)
{
    return sizeof(ct_enrollment_entry);
}
