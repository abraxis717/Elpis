#include "harp_batch_exec.h"
#include <string.h>

typedef struct {
    uint64_t slot;
    hp_page page;
} hb_cache_entry;

typedef struct {
    hb_cache_entry entry[HB_CACHE_LIMIT];
    unsigned count;
    uint64_t occupied;
} hb_cache;

static int hb_validate(
    unsigned layout,
    const hb_request *r
) {
    if (r->at%HP_PAGE ||
        r->region_start%HP_PAGE ||
        r->region_end%HP_PAGE)
        return HO_RANGE;

    if (r->region_start>r->at ||
        r->at>r->region_end ||
        r->region_end-r->at<HP_PAGE)
        return HO_RANGE;

    uint64_t cap=hpk_capacity(layout);

    if (r->current_slot>=cap)
        return HO_RANGE;

    if (r->at!=r->region_start &&
        r->previous_slot>=cap)
        return HO_RANGE;

    return HO_OK;
}

static int hb_fetch(
    const hb_execution *directory,
    unsigned layout,
    unsigned mode,
    uint64_t slot,
    hb_cache *cache,
    hb_metrics *metrics,
    hp_page *out
) {
    unsigned index=0;

    if (mode==HB_DIRECT) {
        index=(unsigned)(
            (slot*UINT64_C(11400714819323198485))
            >>58
        );

        uint64_t bit=UINT64_C(1)<<index;

        if ((cache->occupied&bit) &&
            cache->entry[index].slot==slot) {

            memcpy(
                out,&cache->entry[index].page,
                sizeof *out
            );

            ++metrics->reused_pages;
            return HO_OK;
        }
    }

    if (mode==HB_REUSE) {
        for (unsigned i=0;i<cache->count;++i) {
            if (cache->entry[i].slot==slot) {
                memcpy(
                    out,&cache->entry[i].page,
                    sizeof *out
                );

                ++metrics->reused_pages;
                return HO_OK;
            }
        }
    }

    int rc=directory->read(
        directory->context,layout,slot,out
    );

    if (rc!=HO_OK)
        return rc;

    ++metrics->owner_reads;

    if (mode==HB_DIRECT) {
        hb_cache_entry *entry=
            &cache->entry[index];

        entry->slot=slot;
        memcpy(&entry->page,out,sizeof *out);

        cache->occupied|=UINT64_C(1)<<index;
    }

    if (mode==HB_REUSE) {
        if (cache->count>=HB_CACHE_LIMIT)
            return HO_MAPPING;

        hb_cache_entry *entry=
            &cache->entry[cache->count++];

        entry->slot=slot;
        memcpy(&entry->page,out,sizeof *out);
    }

    return HO_OK;
}

int hb_read_exec(
    const hb_execution *directory,
    unsigned layout,
    unsigned mode,
    const hb_request *request,
    size_t count,
    hp_window *out,
    size_t out_count,
    hb_metrics *metrics
) {
    if (!directory || !directory->read)
        return HP_INVALID;

    if (!directory || !metrics)
        return HO_INVALID;

    if (layout!=HPK_DENSE &&
        layout!=HPK_ALIGNED)
        return HO_INVALID;

    if (mode!=HB_INDEPENDENT &&
        mode!=HB_REUSE &&
        mode!=HB_DIRECT)
        return HO_INVALID;

    if (count>HB_LIMIT ||
        out_count<count)
        return HO_RANGE;

    if (count && (!request || !out))
        return HO_INVALID;

    for (size_t i=0;i<count;++i) {
        int rc=hb_validate(
            layout,&request[i]
        );

        if (rc!=HO_OK)
            return rc;
    }

    hp_window staged[HB_LIMIT];
    hb_cache cache;
    hb_metrics local={0,0,0};

    cache.count=0;
    cache.occupied=0;

    for (size_t i=0;i<count;++i) {
        const hb_request *r=&request[i];

        hp_page current,previous;
        const hp_page *prior=NULL;

        int rc=hb_fetch(
            directory,layout,mode,
            r->current_slot,
            &cache,&local,&current
        );

        if (rc!=HO_OK)
            return rc;

        if (r->at!=r->region_start) {
            rc=hb_fetch(
                directory,layout,mode,
                r->previous_slot,
                &cache,&local,&previous
            );

            if (rc!=HO_OK)
                return rc;

            prior=&previous;
        }

        rc=hp_make_window(
            r->at,
            r->region_start,
            r->region_end,
            &current,prior,&staged[i]
        );

        if (rc!=HP_OK)
            return HO_ENCODING;

        ++local.windows;
    }

    if (count)
        memcpy(
            out,staged,
            count*sizeof staged[0]
        );

    *metrics=local;
    return HO_OK;
}
