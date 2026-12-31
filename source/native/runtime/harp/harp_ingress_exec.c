#include "harp_ingress_exec.h"

#include <string.h>

typedef struct {
    uint32_t physical;
    size_t length;
    uint8_t bytes[HR_PHYSICAL];
} hi_stage;

int hi_append_exec(
    const hi_execution *execution,
    ha_view *v,
    const ha_ticket *ticket,
    const uint16_t *tokens,
    size_t count,
    size_t peak_extra_limit,
    hi_metrics *metrics
) {
    if ((!execution || !execution->context || !execution->inspect || !execution->read || !execution->apply) || !v || !ticket ||
        !tokens || !metrics)
        return HR_INVALID;

    int rc=ha_validate(v);

    if (rc!=HA_OK)
        return rc;

    if (ticket->owner!=v->owner)
        return HA_FOREIGN;

    if (ticket->revision!=v->revision)
        return HA_STALE;

    if (!count ||
        count>HI_MAX_TOKENS ||
        count%HP_PAGE)
        return HR_RANGE;

    size_t pages=count/HP_PAGE;

    if (pages>v->rolling)
        return HR_RANGE;

    if (v->revision==UINT64_MAX ||
        pages>UINT64_MAX/HA_PAGE-v->end)
        return HR_EXHAUSTED;

    /*
     * Validate every input symbol before
     * staging any physical owner payload.
     */

    hp_page encoded[HI_MAX_PAGES];

    for (size_t i=0;i<pages;++i) {
        rc=hp_encode(
            tokens+i*HP_PAGE,
            HP_PAGE,&encoded[i]
        );

        if (rc!=HP_OK)
            return rc;
    }

    ha_view next=*v;

    next.end+=pages;
    ++next.revision;

    if (next.end-next.oldest>next.rolling)
        next.oldest=next.end-next.rolling;

    rc=ha_validate(&next);

    if (rc!=HA_OK)
        return rc;

    ha_ticket nt={
        next.owner,next.revision
    };

    gdc_stats stats;

    int inspect_rc=execution->inspect(
        execution->context,&stats);
    if(inspect_rc)return inspect_rc;

    hi_stage staged[HI_MAX_PHYSICAL];
    size_t used=0;

    for (size_t i=0;i<pages;++i) {
        uint64_t slot;

        rc=ha_slot(
            &next,&nt,
            (v->end+i)*HA_PAGE,
            &slot
        );

        if (rc!=HA_OK)
            return rc;

        uint32_t physical=(uint32_t)(
            slot/HR_PER_PHYSICAL
        );

        uint32_t offset=(uint32_t)(
            (slot%HR_PER_PHYSICAL)*HR_ENCODED
        );

        uint64_t base=
            (uint64_t)physical*HR_PHYSICAL;

        if (base>=HR_CAPACITY)
            return HR_RANGE;

        size_t length=
            (size_t)(HR_CAPACITY-base);

        if (length>HR_PHYSICAL)
            length=HR_PHYSICAL;

        if ((size_t)offset+HR_ENCODED>length)
            return HR_RANGE;

        size_t j=0;

        while (j<used &&
               staged[j].physical!=physical)
            ++j;

        if (j==used) {
            if (used==HI_MAX_PHYSICAL)
                return HR_RANGE;

            int read_rc=execution->read(
                execution->context,
                (uint32_t)base,
                staged[j].bytes,length);
            if(read_rc)return read_rc;

            staged[j].physical=physical;
            staged[j].length=length;

            ++used;
        }

        memcpy(
            staged[j].bytes+offset,
            &encoded[i],
            sizeof encoded[i]
        );
    }

    /*
     * The owner requires sorted, unique
     * physical page changes.
     *
     * Sort descriptors, not payload buffers.
     */

    gdc_owned_change changes[HI_MAX_PHYSICAL];

    uint32_t published=0;

    for (size_t i=0;i<used;++i) {
        gdc_owned_change c={
            .page=staged[i].physical,
            .operation=1,
            .bytes=staged[i].bytes,
            .length=staged[i].length
        };

        size_t j=i;

        while (j &&
               changes[j-1].page>c.page) {
            changes[j]=changes[j-1];
            --j;
        }

        changes[j]=c;

        published+=(uint32_t)staged[i].length;
    }

    hi_metrics result={
        (uint32_t)pages,
        (uint32_t)used,
        (uint32_t)(pages*HR_ENCODED),
        published
    };

    /*
     * All fallible adapter operations have
     * completed before authoritative mutation.
     */

    int apply_rc=execution->apply(
        execution->context,changes,used,
        stats.revision,peak_extra_limit);
    if(apply_rc)return apply_rc;

    *v=next;
    *metrics=result;

    return HR_OK;
}
