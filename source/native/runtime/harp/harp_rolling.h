#ifndef ELPIS_EXPERIMENTAL_HARP_ROLLING_H
#define ELPIS_EXPERIMENTAL_HARP_ROLLING_H

#include "harp_address.h"
#include "harp_page.h"
#include "elpis/geodome_context.h"

enum {
    HR_OK=0,
    HR_INVALID=500,
    HR_RANGE=501,
    HR_OWNER=502,
    HR_EXHAUSTED=503
};

enum {
    HR_PHYSICAL=1024,
    HR_PER_PHYSICAL=28,
    HR_ENCODED=36,
    HR_CAPACITY=10000000
};

/*
 * Qualification adapter.
 *
 * The caller must exclusively serialize the
 * directory and descriptor throughout the call.
 *
 * The directory must already contain the physical
 * pages reserved for this rolling context.
 *
 * This interface does not independently establish
 * owner identity, admission or resource authority.
 */

int hr_append(
    gdc_directory *d,
    ha_view *v,
    const ha_ticket *ticket,
    const uint16_t *tokens,
    size_t count,
    size_t peak_extra_limit
);

int hr_read(
    const gdc_directory *d,
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    hp_page *out
);

#endif
