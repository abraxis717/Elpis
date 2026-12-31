#include "harp_authority.h"

#include <stddef.h>
#include <string.h>

/*
 * Compare the authenticated session representation.
 *
 * The production integration must use the existing
 * canonical session comparator if its representation
 * contains padding or noncanonical fields.
 */
static int same_session(
    const eve_coordinate *a,
    const eve_coordinate *b)
{
    return
        a->session.instance==b->session.instance &&
        memcmp(a->session.session,
               b->session.session,32)==0 &&
        a->session.generation==b->session.generation &&
        memcmp(a->session.state_root,
               b->session.state_root,32)==0;
}

static int current_state(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision)
{
    if(!s || !current)
        return HAU_INVALID;

    if(s->active!=1)
        return HAU_INACTIVE;

    if(s->reserved ||
       ha_validate(&s->view)!=HA_OK)
        return HAU_STATE;

    if(!current->store_instance ||
       s->view.owner!=s->coordinate.store_instance)
        return HAU_STATE;

    if(current->store_instance!=
       s->coordinate.store_instance)
        return HAU_FOREIGN;

    if(!same_session(current,&s->coordinate))
        return HAU_SESSION;

    if(current->revision!=s->coordinate.revision)
        return HAU_EVIDENCE_STALE;

    if(physical_revision!=s->physical_revision)
        return HAU_PHYSICAL_STALE;

    return HAU_OK;
}

int hau_initialize(
    hau_state *out,
    const eve_coordinate *coordinate,
    uint64_t physical_revision,
    uint32_t pinned,
    uint32_t rolling,
    uint64_t oldest,
    uint64_t end)
{
    if(!out || !coordinate ||
       !coordinate->store_instance)
        return HAU_INVALID;

    /*
     * Storage must be zero-initialized exactly once
     * by its enclosing owner.
     *
     * Subsequent initialization is permitted only
     * after local invalidation.
     */
    if(out->active || out->reserved)
        return HAU_STATE;

    if(out->view.owner &&
       out->view.owner!=coordinate->store_instance)
        return HAU_FOREIGN;

    if(out->view.revision==UINT64_MAX)
        return HAU_EXHAUSTED;

    hau_state next={0};

    next.view.owner=coordinate->store_instance;
    next.view.revision=out->view.revision+1;
    next.view.oldest=oldest;
    next.view.end=end;
    next.view.pinned=pinned;
    next.view.rolling=rolling;

    if(ha_validate(&next.view)!=HA_OK)
        return HAU_INVALID;

    next.coordinate=*coordinate;
    next.physical_revision=physical_revision;
    next.active=1;

    *out=next;

    return HAU_OK;
}

int hau_sample(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision,
    hau_snapshot *out)
{
    if(!out)
        return HAU_INVALID;

    int rc=current_state(
        s,current,physical_revision);

    if(rc)return rc;

    hau_snapshot next={0};

    next.coordinate=*current;
    next.logical_revision=s->view.revision;
    next.physical_revision=physical_revision;

    *out=next;

    return HAU_OK;
}

int hau_validate(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot)
{
    if(!snapshot)
        return HAU_INVALID;

    int rc=current_state(
        s,current,physical_revision);

    if(rc)return rc;

    if(snapshot->coordinate.store_instance!=
       current->store_instance)
        return HAU_FOREIGN;

    if(!same_session(
        &snapshot->coordinate,current))
        return HAU_SESSION;

    if(snapshot->coordinate.revision!=
       current->revision)
        return HAU_EVIDENCE_STALE;

    if(snapshot->logical_revision!=
       s->view.revision)
        return HAU_LOGICAL_STALE;

    if(snapshot->physical_revision!=
       physical_revision)
        return HAU_PHYSICAL_STALE;

    return HAU_OK;
}

int hau_prepare_append(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot,
    uint32_t pages,
    hau_state *out)
{
    if(!out || out==s)
        return HAU_INVALID;

    int rc=hau_validate(
        s,current,physical_revision,snapshot);

    if(rc)return rc;

    if(!pages || pages>32 ||
       pages>s->view.rolling)
        return HAU_INVALID;

    if(s->view.revision==UINT64_MAX ||
       physical_revision==UINT64_MAX ||
       pages>UINT64_MAX/HA_PAGE-s->view.end)
        return HAU_EXHAUSTED;

    hau_state next=*s;

    next.view.end+=pages;
    ++next.view.revision;
    ++next.physical_revision;

    if(next.view.end-next.view.oldest>
       next.view.rolling)
        next.view.oldest=
            next.view.end-next.view.rolling;

    if(ha_validate(&next.view)!=HA_OK)
        return HAU_STATE;

    *out=next;

    return HAU_OK;
}

void hau_invalidate(hau_state *s)
{
    if(s){
        const uint64_t owner=s->view.owner;
        const uint64_t revision=s->view.revision;

        memset(s,0,sizeof *s);

        /*
         * Retain only the owner-scoped lifecycle
         * watermark. No active authority survives.
         */
        s->view.owner=owner;
        s->view.revision=revision;
    }
}


static int same_lineage(
    const eve_coordinate *a,
    const eve_coordinate *b)
{
    return
        a->session.instance==b->session.instance &&
        memcmp(a->session.session,
               b->session.session,32)==0;
}

int hau_synchronize(
    hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision)
{
    if(!s || !current)
        return HAU_INVALID;

    if(s->active!=1)
        return HAU_INACTIVE;

    if(s->reserved ||
       ha_validate(&s->view)!=HA_OK ||
       !s->view.owner ||
       s->view.owner!=s->coordinate.store_instance)
        return HAU_STATE;

    if(current->store_instance!=s->view.owner)
        return HAU_FOREIGN;

    if(!same_lineage(current,&s->coordinate))
        return HAU_SESSION;

    if(physical_revision!=s->physical_revision)
        return HAU_PHYSICAL_STALE;

    if(current->revision<s->coordinate.revision ||
       current->session.generation<
           s->coordinate.session.generation)
        return HAU_EVIDENCE_STALE;

    /*
     * A state-root change without generation
     * progression is not a valid synchronization.
     */
    if(current->session.generation==
           s->coordinate.session.generation &&
       memcmp(current->session.state_root,
              s->coordinate.session.state_root,32))
        return HAU_EVIDENCE_STALE;

    /*
     * The caller must supply a coordinate sampled
     * from the authoritative production owner.
     *
     * Logical residency and lifecycle revision
     * remain unchanged.
     */
    s->coordinate=*current;

    return HAU_OK;
}

int hau_prepare_seal(
    const hau_state *s,
    const eve_coordinate *current,
    uint64_t physical_revision,
    const hau_snapshot *snapshot,
    uint32_t pinned,
    hau_state *out)
{
    if(!out || out==s)
        return HAU_INVALID;

    int rc=hau_validate(
        s,current,physical_revision,snapshot);

    if(rc)return rc;

    if(s->view.pinned || s->view.oldest)
        return HAU_STATE;

    if(!pinned ||
       pinned>=s->view.rolling ||
       s->view.end!=pinned)
        return HAU_INVALID;

    if(s->view.revision==UINT64_MAX)
        return HAU_EXHAUSTED;

    hau_state next=*s;

    next.view.pinned=pinned;
    next.view.rolling-=pinned;
    next.view.oldest=pinned;
    ++next.view.revision;

    if(ha_validate(&next.view)!=HA_OK)
        return HAU_STATE;

    *out=next;
    return HAU_OK;
}
