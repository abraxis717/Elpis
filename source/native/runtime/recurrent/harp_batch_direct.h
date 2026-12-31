#ifndef ELPIS_EXPERIMENTAL_HARP_BATCH_H
#define ELPIS_EXPERIMENTAL_HARP_BATCH_H

#include "harp_owner.h"

enum {
    HB_LIMIT=32,
    HB_CACHE_LIMIT=64,
    HB_INDEPENDENT=0,
    HB_REUSE=1,
    HB_DIRECT=2
};

typedef struct {
    uint64_t current_slot;
    uint64_t previous_slot;
    uint64_t at;
    uint64_t region_start;
    uint64_t region_end;
} hb_request;

typedef struct {
    uint32_t owner_reads;
    uint32_t reused_pages;
    uint32_t windows;
} hb_metrics;

/*
 * Read-only borrowed owner.
 *
 * Caller must hold external owner serialization
 * throughout the complete batch.
 *
 * Absolute-to-physical correspondence is supplied
 * by the caller and is not authorized here.
 *
 * No output or metrics publication on refusal.
 */

int hb_read_direct(
    const gdc_directory *directory,
    unsigned layout,
    unsigned mode,
    const hb_request *request,
    size_t count,
    hp_window *out,
    size_t out_count,
    hb_metrics *metrics
);

#endif
