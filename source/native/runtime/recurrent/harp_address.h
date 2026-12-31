#ifndef ELPIS_EXPERIMENTAL_HARP_ADDRESS_H
#define ELPIS_EXPERIMENTAL_HARP_ADDRESS_H

#include <stdint.h>
#include <stddef.h>

#include "harp_batch.h"

enum {
    HA_OK=0,
    HA_INVALID=400,
    HA_RANGE=401,
    HA_ABSENT=402,
    HA_FOREIGN=403,
    HA_STALE=404
};

enum {
    HA_PAGE=32,
    HA_LIMIT=32,
    HA_MAX_SLOTS=273437
};

/*
 * Borrowed committed address snapshot.
 *
 * All interval fields are expressed in logical
 * pages, not tokens or physical bytes.
 *
 * This descriptor does not own context bytes,
 * publish residency or grant execution authority.
 */

typedef struct {
    uint64_t owner;
    uint64_t revision;
    uint64_t oldest;
    uint64_t end;

    uint32_t pinned;
    uint32_t rolling;
} ha_view;

typedef struct {
    uint64_t owner;
    uint64_t revision;
} ha_ticket;

int ha_validate(const ha_view *v);

int ha_slot(
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    uint64_t *slot
);

int ha_request(
    const ha_view *v,
    const ha_ticket *ticket,
    uint64_t token,
    hb_request *out
);

int ha_batch(
    const ha_view *v,
    const ha_ticket *ticket,
    const uint64_t *tokens,
    size_t count,
    hb_request *out,
    size_t capacity
);

#endif
