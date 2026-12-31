#include "recurrent_binding_private.h"
#include "recurrent_binding.h"

_Static_assert(sizeof(rb_entry)==32,
               "binding entry ABI");

_Static_assert(sizeof(rb_result)==24,
               "binding result ABI");

_Static_assert(sizeof(ha_view)==40,
               "qualified HARP view ABI");

static int rb_same_view(
    const ha_view *a,
    const ha_view *b
) {
    return
        a->owner == b->owner &&
        a->revision == b->revision &&
        a->oldest == b->oldest &&
        a->end == b->end &&
        a->pinned == b->pinned &&
        a->rolling == b->rolling;
}

int rb_view_status(
    const rb_plane *p,
    const ha_view *v
) {
    if (!p || !v)
        return RB_INVALID;

    if (!p->active)
        return RB_INACTIVE;

    if (p->reserved)
        return RB_STATE;

    if (v->owner != p->owner)
        return RB_FOREIGN;

    if (ha_validate(v) != HA_OK)
        return RB_INVALID;

    if (v->revision != p->revision_floor)
        return RB_STALE;

    if (!rb_same_view(v,&p->current))
        return RB_STATE;

    return RB_OK;
}

int rb_prepare_activate(
    const rb_plane *p,
    const ha_view *v
) {
    if (!p || !v)
        return RB_INVALID;

    if (p->active || p->reserved)
        return RB_STATE;

    if (ha_validate(v) != HA_OK)
        return RB_INVALID;

    if (p->owner && p->owner != v->owner)
        return RB_FOREIGN;

    if (p->epoch == UINT64_MAX)
        return RB_EXHAUSTED;

    if (p->epoch &&
        v->revision <= p->revision_floor)
        return RB_STALE;

    /*
     * New binding lifecycle must begin with
     * an empty, unsealed HARP context.
     */
    if (v->oldest || v->end || v->pinned)
        return RB_STATE;

    return RB_OK;
}

/* Requires successful preparation under owner serialization. */
void rb_publish_activate(
    rb_plane *p,
    const ha_view *v
) {
    p->owner=v->owner;
    p->epoch++;
    p->revision_floor=v->revision;
    p->current=*v;
    p->active=1;
}

int rb_activate(
    rb_plane *p,
    const ha_view *v
) {
    int rc=rb_prepare_activate(p,v);
    if(rc!=RB_OK)
        return rc;

    rb_publish_activate(p,v);
    return RB_OK;
}

int rb_prepare_sync(
    const rb_plane *p,
    const ha_view *v
) {
    if (!p || !v)
        return RB_INVALID;

    if (!p->active)
        return RB_INACTIVE;

    if (p->reserved)
        return RB_STATE;

    if (v->owner != p->owner)
        return RB_FOREIGN;

    if (ha_validate(v) != HA_OK)
        return RB_INVALID;

    if (v->revision < p->revision_floor)
        return RB_STALE;

    const ha_view *old=&p->current;

    if (v->revision == p->revision_floor)
        return rb_same_view(v,old)
            ? RB_OK : RB_STATE;

    if (v->end < old->end ||
        v->oldest < old->oldest)
        return RB_STATE;

    /*
     * Total logical capacity is immutable
     * throughout one activation lifecycle.
     */
    if ((uint64_t)v->pinned + v->rolling !=
        (uint64_t)old->pinned + old->rolling)
        return RB_STATE;

    /*
     * A sealed prefix cannot change.
     *
     * The only permitted prefix transition
     * is the existing descriptor-only seal.
     */
    if (old->pinned) {
        if (v->pinned != old->pinned)
            return RB_STATE;
    } else if (v->pinned) {
        if (old->oldest ||
            v->pinned != old->end ||
            v->oldest != v->pinned ||
            v->end != old->end)
            return RB_STATE;
    }

    return RB_OK;
}

/* No fallible work after physical publication. */
void rb_publish_sync(
    rb_plane *p,
    const ha_view *v
) {
    if(v->revision==p->revision_floor)
        return;

    p->current=*v;
    p->revision_floor=v->revision;
}

int rb_sync(
    rb_plane *p,
    const ha_view *v
) {
    int rc=rb_prepare_sync(p,v);
    if(rc!=RB_OK)
        return rc;

    rb_publish_sync(p,v);
    return RB_OK;
}

int rb_prepare_retire(const rb_plane *p) {
    if (!p)
        return RB_INVALID;

    if (!p->active)
        return RB_INACTIVE;

    if (p->reserved)
        return RB_STATE;

    /*
     * Constant-time invalidation.
     * Entries are not swept or cleared.
     *
     * A subsequent activation advances epoch.
     */
    return RB_OK;
}

void rb_publish_retire(rb_plane *p)
{
    p->active=0;
}

int rb_retire(rb_plane *p)
{
    int rc=rb_prepare_retire(p);
    if(rc!=RB_OK)
        return rc;

    rb_publish_retire(p);
    return RB_OK;
}

static int rb_address_status(
    const ha_view *v,
    uint64_t address
) {
    if (address % HA_PAGE)
        return RB_INVALID;

    ha_ticket ticket={
        v->owner,
        v->revision
    };

    uint64_t slot=UINT64_MAX;

    int rc=ha_slot(
        v,&ticket,address,&slot
    );

    if (rc==HA_ABSENT)
        return RB_ABSENT;

    if (rc!=HA_OK)
        return rc;

    return RB_OK;
}

int rb_observe(
    rb_plane *p,
    const ha_view *v,
    unsigned lane,
    unsigned cell,
    uint64_t address
) {
    if (lane>=RB_LANES ||
        cell>=RB_CELLS)
        return RB_INVALID;

    int rc=rb_view_status(p,v);

    if (rc!=RB_OK)
        return rc;

    rc=rb_address_status(v,address);

    if (rc!=RB_OK)
        return rc;

    rb_entry *entry=&p->entries[lane][cell];

    uint32_t observations=1;

    if (entry->valid &&
        entry->epoch==p->epoch &&
        entry->address==address) {
        observations=entry->observations;

        if (observations<UINT32_MAX)
            observations++;
    }

    rb_entry next={
        address,
        p->epoch,
        v->revision,
        observations,
        1
    };

    *entry=next;

    return RB_OK;
}

int rb_resolve(
    const rb_plane *p,
    const ha_view *v,
    unsigned lane,
    unsigned cell,
    rb_result *out
) {
    if (!out ||
        lane>=RB_LANES ||
        cell>=RB_CELLS)
        return RB_INVALID;

    int rc=rb_view_status(p,v);

    if (rc!=RB_OK)
        return rc;

    const rb_entry *entry=
        &p->entries[lane][cell];

    if (!entry->valid ||
        entry->epoch!=p->epoch)
        return RB_ABSENT;

    if (entry->observed_revision>
        v->revision)
        return RB_STATE;

    rc=rb_address_status(
        v,entry->address
    );

    if (rc!=RB_OK)
        return rc;

    rb_result result={
        entry->address,
        entry->observed_revision,
        entry->observations,
        0
    };

    *out=result;

    return RB_OK;
}
