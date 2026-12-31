#include "harp_address.h"

#include <string.h>

#define HA_MAX_PAGE (UINT64_MAX / HA_PAGE)

int ha_validate(const ha_view *v)
{
    if (!v || !v->owner || !v->revision)
        return HA_INVALID;

    if (!v->rolling)
        return HA_RANGE;

    if ((uint64_t)v->pinned+v->rolling >
        HA_MAX_SLOTS)
        return HA_RANGE;

    if (v->oldest<v->pinned ||
        v->end<v->oldest ||
        v->end>HA_MAX_PAGE)
        return HA_RANGE;

    if (v->end-v->oldest>v->rolling)
        return HA_RANGE;

    return HA_OK;
}

static int ha_admit(
    const ha_view *v,
    const ha_ticket *ticket
) {
    int rc=ha_validate(v);

    if (rc!=HA_OK)
        return rc;

    if (!ticket)
        return HA_INVALID;

    if (ticket->owner!=v->owner)
        return HA_FOREIGN;

    if (ticket->revision!=v->revision)
        return HA_STALE;

    return HA_OK;
}

static int ha_resolve(
    const ha_view *v,
    uint64_t page,
    uint64_t *slot
) {
    if (page<v->pinned) {
        *slot=page;
        return HA_OK;
    }

    if (page<v->oldest || page>=v->end)
        return HA_ABSENT;

    *slot=v->pinned+
        (page-v->pinned)%v->rolling;

    return HA_OK;
}

int ha_slot(
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    uint64_t *slot
) {
    if (!slot)
        return HA_INVALID;

    int rc=ha_admit(v,ticket);

    if (rc!=HA_OK)
        return rc;

    if (token%HA_PAGE)
        return HA_RANGE;

    uint64_t staged;

    rc=ha_resolve(
        v,token/HA_PAGE,&staged
    );

    if (rc!=HA_OK)
        return rc;

    *slot=staged;

    return HA_OK;
}

static int ha_build(
    const ha_view *v,
    uint64_t token,
    hb_request *out
) {
    if (token%HA_PAGE)
        return HA_RANGE;

    uint64_t page=token/HA_PAGE;
    uint64_t slot;

    int rc=ha_resolve(v,page,&slot);

    if (rc!=HA_OK)
        return rc;

    uint64_t lower,upper;

    if (page<v->pinned) {
        lower=0;
        upper=v->pinned;
    } else {
        /*
         * Pinned and rolling regions remain
         * separate, including when adjacent.
         *
         * This follows the recovered tower
         * candidate validity contract.
         */
        lower=v->oldest;
        upper=v->end;
    }

    uint64_t previous=UINT64_MAX;

    if (page>lower) {
        rc=ha_resolve(
            v,page-1,&previous
        );

        if (rc!=HA_OK)
            return rc;
    }

    hb_request staged={
        slot,
        previous,
        token,
        lower*HA_PAGE,
        upper*HA_PAGE
    };

    *out=staged;

    return HA_OK;
}

int ha_request(
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    hb_request *out
) {
    if (!out)
        return HA_INVALID;

    int rc=ha_admit(v,ticket);

    if (rc!=HA_OK)
        return rc;

    return ha_build(v,token,out);
}

int ha_batch(
    const ha_view *v,
    const ha_ticket *ticket,
    const uint64_t *tokens,
    size_t count,
    hb_request *out,
    size_t capacity
) {
    int rc=ha_admit(v,ticket);

    if (rc!=HA_OK)
        return rc;

    if (count>HA_LIMIT ||
        count>capacity)
        return HA_RANGE;

    if (!count)
        return HA_OK;

    if (!tokens || !out)
        return HA_INVALID;

    hb_request staged[HA_LIMIT];

    for (size_t i=0;i<count;++i) {
        rc=ha_build(
            v,tokens[i],&staged[i]
        );

        if (rc!=HA_OK)
            return rc;
    }

    memcpy(
        out,staged,
        count*sizeof staged[0]
    );

    return HA_OK;
}
