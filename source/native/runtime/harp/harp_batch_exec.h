#ifndef ELPIS_HARP_BATCH_EXEC_H
#define ELPIS_HARP_BATCH_EXEC_H

#include "harp_batch_direct.h"

/*
 * Synchronous borrowed execution capability.
 *
 * The caller retains exclusive owner serialization.
 * The callback must publish a complete encoded page
 * only on success.
 *
 * No retained callback, owner or cache state.
 */
typedef struct {
    void *context;

    int (*read)(
        void *context,
        unsigned layout,
        uint64_t slot,
        hp_page *out
    );
} hb_execution;

int hb_read_exec(
    const hb_execution *execution,
    unsigned layout,
    unsigned mode,
    const hb_request *request,
    size_t count,
    hp_window *out,
    size_t out_count,
    hb_metrics *metrics
);

#endif
