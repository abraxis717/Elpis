#ifndef ELPIS_HARP_INGRESS_EXEC_H
#define ELPIS_HARP_INGRESS_EXEC_H

#include "harp_ingress.h"

/*
 * Internal borrowed execution interface.
 *
 * Not an owner or a public authority credential.
 * Callbacks execute synchronously under external
 * serialization. No callback or context is retained.
 *
 * inspect and read must conserve output on refusal.
 * apply must provide atomic physical publication.
 */

typedef struct {
    void *context;

    int (*inspect)(
        void *,
        gdc_stats *
    );

    int (*read)(
        void *,
        uint32_t,
        void *,
        size_t
    );

    int (*apply)(
        void *,
        const gdc_owned_change *,
        size_t,
        uint64_t,
        size_t
    );
} hi_execution;

int hi_append_exec(
    const hi_execution *,
    ha_view *,
    const ha_ticket *,
    const uint16_t *,
    size_t,
    size_t,
    hi_metrics *
);

#endif
