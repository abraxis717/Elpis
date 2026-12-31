#include "harp_rolling.h"

#include <string.h>
#include <stdint.h>

static int hr_location(
    uint64_t slot,
    uint32_t *physical,
    uint32_t *offset,
    size_t *length
) {
    if (slot>=HA_MAX_SLOTS)
        return HR_RANGE;

    uint64_t p=slot/HR_PER_PHYSICAL;
    uint64_t start=p*HR_PHYSICAL;

    uint32_t off=(uint32_t)(
        (slot%HR_PER_PHYSICAL)*HR_ENCODED
    );

    if (start>=HR_CAPACITY)
        return HR_RANGE;

    size_t len=(size_t)(HR_CAPACITY-start);

    if (len>HR_PHYSICAL)
        len=HR_PHYSICAL;

    if ((size_t)off+HR_ENCODED>len)
        return HR_RANGE;

    *physical=(uint32_t)p;
    *offset=off;
    *length=len;

    return HR_OK;
}

int hr_read(
    const gdc_directory *d,
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    hp_page *out
) {
    if (!d || !out)
        return HR_INVALID;

    uint64_t slot;

    int rc=ha_slot(v,ticket,token,&slot);

    if (rc!=HA_OK)
        return rc;

    uint32_t physical,offset;
    size_t length;

    rc=hr_location(
        slot,&physical,&offset,&length
    );

    if (rc!=HR_OK)
        return rc;

    gdc_mapping m;

    uint32_t address=
        physical*HR_PHYSICAL+offset;

    if (gdc_resolve_mapping(
            d,address,&m
        )!=GDC_OK)
        return HR_OWNER;

    hp_page staged;

    if (gdc_owned_copy(
            d,&m,&staged,sizeof staged
        )!=GDC_OK)
        return HR_OWNER;

    *out=staged;

    return HR_OK;
}

int hr_append(
    gdc_directory *d,
    ha_view *v,
    const ha_ticket *ticket,
    const uint16_t *tokens,
    size_t count,
    size_t peak_extra_limit
) {
    if (!d || !v || !ticket || !tokens)
        return HR_INVALID;

    int rc=ha_validate(v);

    if (rc!=HA_OK)
        return rc;

    if (ticket->owner!=v->owner)
        return HA_FOREIGN;

    if (ticket->revision!=v->revision)
        return HA_STALE;

    if (v->revision==UINT64_MAX ||
        v->end>=UINT64_MAX/HA_PAGE)
        return HR_EXHAUSTED;

    hp_page encoded;

    rc=hp_encode(tokens,count,&encoded);

    if (rc!=HP_OK)
        return rc;

    /*
     * Construct the prospective descriptor
     * before mutating the physical owner.
     */

    ha_view next=*v;

    ++next.end;
    ++next.revision;

    if (next.end-next.oldest>next.rolling)
        ++next.oldest;

    rc=ha_validate(&next);

    if (rc!=HA_OK)
        return rc;

    ha_ticket next_ticket={
        next.owner,next.revision
    };

    uint64_t slot;

    rc=ha_slot(
        &next,&next_ticket,
        v->end*HA_PAGE,&slot
    );

    if (rc!=HA_OK)
        return rc;

    uint32_t physical,offset;
    size_t length;

    rc=hr_location(
        slot,&physical,&offset,&length
    );

    if (rc!=HR_OK)
        return rc;

    gdc_stats stats;
    gdc_mapping mapping;

    if (gdc_inspect(d,&stats)!=GDC_OK)
        return HR_OWNER;

    if (gdc_resolve_mapping(
            d,physical*HR_PHYSICAL,&mapping
        )!=GDC_OK)
        return HR_OWNER;

    /*
     * No additional backing owner.
     * Only the affected physical page is staged.
     */

    uint8_t staging[HR_PHYSICAL];

    if (gdc_owned_copy(
            d,&mapping,staging,length
        )!=GDC_OK)
        return HR_OWNER;

    memcpy(
        staging+offset,
        &encoded,
        sizeof encoded
    );

    /*
     * The owner retains allocation, generation,
     * revision and physical publication authority.
     *
     * No fallible operation follows successful
     * publication before descriptor assignment.
     */

    if (gdc_owned_publish(
            d,physical,staging,length,
            stats.revision,peak_extra_limit
        )!=GDC_OK)
        return HR_OWNER;

    *v=next;

    return HR_OK;
}
