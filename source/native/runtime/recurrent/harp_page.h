#ifndef ELPIS_EXPERIMENTAL_HARP_PAGE_H
#define ELPIS_EXPERIMENTAL_HARP_PAGE_H

#include <stddef.h>
#include <stdint.h>

enum {
    HP_PAGE = 32,
    HP_BYTES = 36,
    HP_OVERLAP = 2,
    HP_WINDOW = 34,
    HP_LIMIT = 32,
    HP_PAD = 258,
    HP_TOKEN_MAX = 258,
    HP_CAPACITY = 10000000
};

enum {
    HP_OK = 0,
    HP_INVALID = 1,
    HP_RANGE = 2,
    HP_ENCODING = 3,
    HP_ABSENT = 4
};

/*
 * Caller-owned buffers.
 * Fixed-width canonical representation.
 * No native struct serialization.
 */

typedef struct {
    uint8_t bytes[HP_BYTES];
} hp_page;

typedef struct {
    uint16_t token[HP_WINDOW];
    uint8_t valid[HP_WINDOW];
} hp_window;

int hp_encode(
    const uint16_t *tokens,
    size_t count,
    hp_page *out
);

int hp_decode(
    const hp_page *page,
    uint16_t *out,
    size_t count
);

int hp_token_at(
    const hp_page *page,
    unsigned index,
    uint16_t *out
);

int hp_offset(
    uint64_t slot,
    uint32_t *out
);

/*
 * Absolute logical token addresses.
 *
 * region_start and region_end describe ONE
 * contiguous admitted region. The caller must
 * resolve pinned versus rolling ownership.
 *
 * previous is required only when at > region_start.
 * No overlap is permitted across region boundaries.
 */

int hp_make_window(
    uint64_t at,
    uint64_t region_start,
    uint64_t region_end,
    const hp_page *current,
    const hp_page *previous,
    hp_window *out
);

#endif
