#ifndef ELPIS_EXPERIMENTAL_HARP_INGRESS_H
#define ELPIS_EXPERIMENTAL_HARP_INGRESS_H

#include "harp_rolling.h"

enum {
    HI_MAX_PAGES=32,
    HI_MAX_PHYSICAL=5,
    HI_MAX_TOKENS=1024
};

typedef struct {
    uint32_t logical_pages;
    uint32_t physical_pages;
    uint32_t encoded_bytes;
    uint32_t published_bytes;
} hi_metrics;

/*
 * Exclusive external serialization required.
 *
 * count is the number of input tokens.
 * Only complete logical pages are admitted.
 *
 * A transaction cannot exceed rolling capacity.
 * Output metrics remain unchanged on refusal.
 *
 * The directory must already contain the
 * physical backing reserved for the context.
 */

int hi_append(
    gdc_directory *d,
    ha_view *v,
    const ha_ticket *ticket,
    const uint16_t *tokens,
    size_t count,
    size_t peak_extra_limit,
    hi_metrics *metrics
);

#endif
