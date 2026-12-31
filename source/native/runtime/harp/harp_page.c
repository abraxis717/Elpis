#include "harp_page.h"
#include <string.h>

_Static_assert(sizeof(hp_page)==HP_BYTES,
               "canonical page extent");

static uint16_t hp_raw(
    const hp_page *p,
    unsigned i
) {
    unsigned high =
        (p->bytes[HP_PAGE+i/8] >> (i%8)) & 1u;

    return (uint16_t)(
        (unsigned)p->bytes[i] | (high<<8)
    );
}

static int hp_valid_page(const hp_page *p)
{
    if (!p) return HP_INVALID;

    for (unsigned i=0;i<HP_PAGE;++i)
        if (hp_raw(p,i)>HP_TOKEN_MAX)
            return HP_ENCODING;

    return HP_OK;
}

int hp_encode(
    const uint16_t *tokens,
    size_t count,
    hp_page *out
) {
    if (!tokens || !out) return HP_INVALID;
    if (count!=HP_PAGE) return HP_RANGE;

    hp_page staged={{0}};

    for (unsigned i=0;i<HP_PAGE;++i) {
        unsigned t=tokens[i];

        if (t>HP_TOKEN_MAX) return HP_RANGE;

        staged.bytes[i]=(uint8_t)(t&255u);

        staged.bytes[HP_PAGE+i/8] |=
            (uint8_t)(((t>>8)&1u)<<(i%8));
    }

    memcpy(out,&staged,sizeof staged);
    return HP_OK;
}

int hp_decode(
    const hp_page *page,
    uint16_t *out,
    size_t count
) {
    if (!page || !out) return HP_INVALID;
    if (count!=HP_PAGE) return HP_RANGE;

    uint16_t staged[HP_PAGE];

    for (unsigned i=0;i<HP_PAGE;++i) {
        staged[i]=hp_raw(page,i);

        if (staged[i]>HP_TOKEN_MAX)
            return HP_ENCODING;
    }

    memcpy(out,staged,sizeof staged);
    return HP_OK;
}

int hp_token_at(
    const hp_page *page,
    unsigned index,
    uint16_t *out
) {
    if (!page || !out) return HP_INVALID;
    if (index>=HP_PAGE) return HP_RANGE;

    uint16_t value=hp_raw(page,index);

    if (value>HP_TOKEN_MAX)
        return HP_ENCODING;

    *out=value;
    return HP_OK;
}

int hp_offset(uint64_t slot,uint32_t *out)
{
    if (!out) return HP_INVALID;

    if (slot>=(uint64_t)HP_CAPACITY/HP_BYTES)
        return HP_RANGE;

    *out=(uint32_t)(slot*HP_BYTES);
    return HP_OK;
}

int hp_make_window(
    uint64_t at,
    uint64_t region_start,
    uint64_t region_end,
    const hp_page *current,
    const hp_page *previous,
    hp_window *out
) {
    if (!current || !out) return HP_INVALID;

    if (at%HP_PAGE ||
        region_start%HP_PAGE ||
        region_end%HP_PAGE)
        return HP_RANGE;

    if (region_start>at ||
        at>region_end ||
        region_end-at<HP_PAGE)
        return HP_RANGE;

    hp_window staged;
    memset(&staged,0,sizeof staged);

    int rc=hp_decode(
        current,
        staged.token+HP_OVERLAP,
        HP_PAGE
    );

    if (rc!=HP_OK) return rc;

    memset(
        staged.valid+HP_OVERLAP,
        1,
        HP_PAGE
    );

    if (at==region_start) {
        staged.token[0]=HP_PAD;
        staged.token[1]=HP_PAD;
    } else {
        if (!previous) return HP_ABSENT;

        rc=hp_valid_page(previous);
        if (rc!=HP_OK) return rc;

        staged.token[0]=hp_raw(previous,30);
        staged.token[1]=hp_raw(previous,31);
        staged.valid[0]=1;
        staged.valid[1]=1;
    }

    memcpy(out,&staged,sizeof staged);
    return HP_OK;
}
