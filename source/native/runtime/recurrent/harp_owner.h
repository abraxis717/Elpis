#ifndef ELPIS_EXPERIMENTAL_HARP_OWNER_H
#define ELPIS_EXPERIMENTAL_HARP_OWNER_H

#include "harp_packing.h"
#include "elpis/geodome_context.h"

enum {
    HO_OK=0,
    HO_INVALID=100,
    HO_RANGE=101,
    HO_MAPPING=102,
    HO_FOREIGN=103,
    HO_ENCODING=104,
    HO_OWNER_STATUS_BASE=200
};

/*
 * Borrowed directory identity, not an owning pointer.
 *
 * Lifetime restricted to the same live directory.
 * External serialization is mandatory.
 *
 * This descriptor is NOT a RuntimeCore capability
 * or a durable cross-session locator.
 */
typedef struct {
    const gdc_directory *directory;
    uint64_t slot;
    uint32_t layout;
    uint32_t count;
    gdc_mapping fragment[2];
} ho_binding;

int ho_bind(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t slot,
    ho_binding *out
);

int ho_copy(
    const gdc_directory *directory,
    const ho_binding *binding,
    hp_page *out
);

int ho_read(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t slot,
    hp_page *out
);

/*
 * Physical slots and absolute logical token addresses
 * are independent caller-supplied domains.
 *
 * Their authoritative correspondence is not established
 * by this experimental consumer.
 */
int ho_window(
    const gdc_directory *directory,
    unsigned layout,
    uint64_t current_slot,
    uint64_t previous_slot,
    uint64_t at,
    uint64_t region_start,
    uint64_t region_end,
    hp_window *out
);

#endif
