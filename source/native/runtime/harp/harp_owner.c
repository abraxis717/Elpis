#include "harp_owner.h"
#include <string.h>

static int ho_status(gdc_status rc)
{
    return rc==GDC_OK
        ? HO_OK
        : HO_OWNER_STATUS_BASE+(int)rc;
}

static uint32_t ho_address(
    const hpk_fragment *f
) {
    return f->page*HPK_PHYSICAL+f->offset;
}

int ho_bind(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t slot,
    ho_binding *out
) {
    if (!directory || !out)
        return HO_INVALID;

    hpk_mapping packing;

    if (hpk_map(layout,slot,&packing)!=HP_OK)
        return HO_RANGE;

    ho_binding staged;
    memset(&staged,0,sizeof staged);

    staged.directory=directory;
    staged.slot=slot;
    staged.layout=layout;
    staged.count=packing.count;

    for (unsigned i=0;i<packing.count;++i) {
        const hpk_fragment *f=&packing.fragment[i];

        gdc_status rc=gdc_resolve_mapping(
            directory,
            ho_address(f),
            &staged.fragment[i]
        );

        if (rc!=GDC_OK)
            return ho_status(rc);

        if (staged.fragment[i].available<f->length)
            return HO_MAPPING;
    }

    memcpy(out,&staged,sizeof staged);
    return HO_OK;
}

int ho_copy(
    const gdc_directory *directory,
    const ho_binding *binding,
    hp_page *out
) {
    if (!directory || !binding || !out)
        return HO_INVALID;

    if (binding->directory!=directory)
        return HO_FOREIGN;

    hpk_mapping packing;

    if (hpk_map(
        binding->layout,
        binding->slot,
        &packing
    )!=HP_OK)
        return HO_RANGE;

    if (binding->count!=packing.count)
        return HO_MAPPING;

    hp_page staged;
    unsigned consumed=0;

    for (unsigned i=0;i<packing.count;++i) {
        const hpk_fragment *f=&packing.fragment[i];
        const gdc_mapping *m=&binding->fragment[i];

        if (m->address!=ho_address(f) ||
            m->available<f->length)
            return HO_MAPPING;

        /*
         * Existing owner copy validates the mapping.
         * No additional pointer to backing is exposed.
         *
         * Staging conserves caller output even when
         * a later fragment is stale or absent.
         */
        gdc_status rc=gdc_owned_copy(
            directory,
            m,
            staged.bytes+consumed,
            f->length
        );

        if (rc!=GDC_OK)
            return ho_status(rc);

        consumed+=f->length;
    }

    if (consumed!=HP_BYTES)
        return HO_MAPPING;

    memcpy(out,&staged,sizeof staged);
    return HO_OK;
}

int ho_read(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t slot,
    hp_page *out
) {
    if (!out) return HO_INVALID;

    ho_binding binding;

    int rc=ho_bind(
        directory,layout,slot,&binding
    );

    if (rc!=HO_OK) return rc;

    return ho_copy(directory,&binding,out);
}

int ho_window(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t current_slot,
    uint64_t previous_slot,
    uint64_t at,
    uint64_t region_start,
    uint64_t region_end,
    hp_window *out
) {
    if (!directory || !out)
        return HO_INVALID;

    if (at%HP_PAGE ||
        region_start%HP_PAGE ||
        region_end%HP_PAGE ||
        region_start>at ||
        at>region_end ||
        region_end-at<HP_PAGE)
        return HO_RANGE;

    hp_page current,previous;

    int rc=ho_read(
        directory,layout,current_slot,&current
    );

    if (rc!=HO_OK) return rc;

    const hp_page *prior=NULL;

    if (at!=region_start) {
        rc=ho_read(
            directory,layout,previous_slot,&previous
        );

        if (rc!=HO_OK) return rc;
        prior=&previous;
    }

    int hp=hp_make_window(
        at,region_start,region_end,
        &current,prior,out
    );

    if (hp!=HP_OK)
        return HO_ENCODING;

    return HO_OK;
}
