#ifndef ELPIS_EXPERIMENTAL_HARP_PACKING_H
#define ELPIS_EXPERIMENTAL_HARP_PACKING_H

#include "harp_page.h"

enum {
    HPK_PHYSICAL = 1024,
    HPK_DENSE = 0,
    HPK_ALIGNED = 1,
    HPK_PER_PHYSICAL = HPK_PHYSICAL / HP_BYTES
};

typedef struct {
    uint32_t page;
    uint16_t offset;
    uint16_t length;
} hpk_fragment;

typedef struct {
    hpk_fragment fragment[2];
    uint32_t count;
} hpk_mapping;

uint64_t hpk_capacity(unsigned layout);

int hpk_map(
    unsigned layout,
    uint64_t slot,
    hpk_mapping *out
);

int hpk_inverse(
    unsigned layout,
    uint32_t page,
    uint16_t offset,
    uint64_t *slot
);

#endif
