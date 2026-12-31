#include "harp_packing.h"
#include <string.h>

_Static_assert(sizeof(hpk_fragment)==8,
               "fragment extent");

_Static_assert(sizeof(hpk_mapping)==20,
               "mapping extent");

static int hpk_layout_valid(unsigned layout)
{
    return layout==HPK_DENSE ||
           layout==HPK_ALIGNED;
}

uint64_t hpk_capacity(unsigned layout)
{
    if (layout==HPK_DENSE)
        return HP_CAPACITY/HP_BYTES;

    if (layout==HPK_ALIGNED)
        return
            (uint64_t)(HP_CAPACITY/HPK_PHYSICAL)
                *HPK_PER_PHYSICAL
            +(HP_CAPACITY%HPK_PHYSICAL)/HP_BYTES;

    return 0;
}

int hpk_map(
    unsigned layout,
    uint64_t slot,
    hpk_mapping *out
) {
    if (!out || !hpk_layout_valid(layout))
        return HP_INVALID;

    if (slot>=hpk_capacity(layout))
        return HP_RANGE;

    hpk_mapping staged;
    memset(&staged,0,sizeof staged);

    uint64_t address;

    if (layout==HPK_DENSE) {
        address=slot*HP_BYTES;
    } else {
        address=
            (slot/HPK_PER_PHYSICAL)*HPK_PHYSICAL
            +(slot%HPK_PER_PHYSICAL)*HP_BYTES;
    }

    if (address>HP_CAPACITY-HP_BYTES)
        return HP_RANGE;

    uint32_t page=(uint32_t)(
        address/HPK_PHYSICAL
    );

    uint16_t offset=(uint16_t)(
        address%HPK_PHYSICAL
    );

    unsigned available=HPK_PHYSICAL-offset;

    unsigned first=
        available<HP_BYTES?available:HP_BYTES;

    staged.fragment[0].page=page;
    staged.fragment[0].offset=offset;
    staged.fragment[0].length=(uint16_t)first;
    staged.count=1;

    if (first<HP_BYTES) {
        staged.fragment[1].page=page+1;
        staged.fragment[1].offset=0;
        staged.fragment[1].length=
            (uint16_t)(HP_BYTES-first);

        staged.count=2;
    }

    memcpy(out,&staged,sizeof staged);
    return HP_OK;
}

int hpk_inverse(
    unsigned layout,
    uint32_t page,
    uint16_t offset,
    uint64_t *slot
) {
    if (!slot || !hpk_layout_valid(layout))
        return HP_INVALID;

    if (offset>=HPK_PHYSICAL)
        return HP_RANGE;

    uint64_t address=
        (uint64_t)page*HPK_PHYSICAL+offset;

    if (address>=HP_CAPACITY)
        return HP_RANGE;

    uint64_t result;

    if (layout==HPK_DENSE) {
        if (address%HP_BYTES)
            return HP_RANGE;

        result=address/HP_BYTES;
    } else {
        if (offset%HP_BYTES ||
            offset>=HPK_PER_PHYSICAL*HP_BYTES)
            return HP_RANGE;

        result=
            (uint64_t)page*HPK_PER_PHYSICAL
            +offset/HP_BYTES;
    }

    if (result>=hpk_capacity(layout))
        return HP_RANGE;

    *slot=result;
    return HP_OK;
}
