#include "ersa_lazy.h"

#include <float.h>
#include <math.h>
#include <string.h>

_Static_assert(
    FLT_RADIX == 2 &&
    FLT_MANT_DIG == 24 &&
    FLT_MAX_EXP == 128,
    "FP32 binary format required"
);

/*
 * Every finite FP32 magnitude reaches zero
 * after at most 278 successive halvings
 * under round-to-nearest.
 *
 * A single exponent adjustment is exact when
 * the resulting magnitude remains normal.
 *
 * Subnormal transitions use sequential
 * multiplication to preserve eager rounding.
 */

/*
 * Finite IEEE-754 binary32 domain.
 * Preserve sign, including signed zero.
 *
 * Normal decay is exact exponent subtraction.
 * Subnormal decay preserves each individual
 * round-to-nearest-even transition.
 */

float el_decay(float x, uint64_t steps)
{
    uint32_t bits;
    memcpy(&bits,&x,sizeof(bits));

    const uint32_t sign =
        bits & UINT32_C(0x80000000);

    uint32_t magnitude =
        bits & UINT32_C(0x7fffffff);

    if (!steps || !magnitude)
        return x;

    uint32_t exponent =
        magnitude >> 23;

    uint32_t fraction =
        magnitude & UINT32_C(0x007fffff);

    /*
     * Nonfinite inputs are outside the
     * authenticated resident-state contract.
     */
    if (exponent == 255u)
        return x;

    if (steps >= 278u) {
        bits=sign;
        memcpy(&x,&bits,sizeof(x));
        return x;
    }

    if (exponent) {
        uint64_t normal_steps =
            (uint64_t)exponent-1u;

        if (steps <= normal_steps) {
            exponent -= (uint32_t)steps;

            bits=sign |
                 (exponent<<23) |
                 fraction;

            memcpy(&x,&bits,sizeof(x));
            return x;
        }

        steps -= normal_steps;

        /*
         * At exponent one, the implicit
         * leading bit becomes explicit
         * before the first rounded shift.
         */
        fraction |= UINT32_C(0x00800000);
    }

    /*
     * A 24-bit significand reaches zero
     * after at most 25 rounded halvings.
     *
     * Round upward only when the discarded
     * bit is one and the retained result
     * is odd: ties to even.
     */
    while (steps && fraction) {
        uint32_t q=fraction>>1;

        q += (fraction&1u) & (q&1u);

        fraction=q;
        --steps;
    }

    /*
     * Rounding can produce 0x00800000,
     * which correctly encodes the minimum
     * normal binary32 value.
     */
    bits=sign|fraction;

    memcpy(&x,&bits,sizeof(x));
    return x;
}


static int valid(const el_state *s)
{
    return s && s->cells && s->stamps &&
           s->keys && s->values &&
           s->keys <= EC_MAX_K &&
           s->values <= EC_MAX_V &&
           s->reset_epoch <= s->epoch;
}

int el_init(
    el_state *s,
    float *cells,
    size_t cell_count,
    uint64_t *stamps,
    size_t stamp_count,
    unsigned keys,
    unsigned values)
{
    if (!s || !cells || !stamps)
        return EC_INVALID;

    if (!keys || !values ||
        keys > EC_MAX_K ||
        values > EC_MAX_V ||
        cell_count < (size_t)keys*values ||
        stamp_count < keys)
        return EC_RANGE;

    for (size_t i=0;
         i<(size_t)keys*values; ++i)
        if (!isfinite(cells[i]))
            return EC_DOMAIN;

    /*
     * Epoch zero is reserved.
     * Initial matrix is logically resident
     * at epoch one.
     */

    for (unsigned j=0; j<keys; ++j)
        stamps[j]=1u;

    s->cells=cells;
    s->stamps=stamps;
    s->epoch=1u;
    s->reset_epoch=1u;
    s->keys=keys;
    s->values=values;

    return EC_OK;
}

int el_read(
    const el_state *s,
    unsigned address,
    float *out,
    size_t out_count)
{
    if (!valid(s) || !out)
        return EC_INVALID;

    if (address>=s->keys ||
        out_count<s->values)
        return EC_RANGE;

    uint64_t stamp=s->stamps[address];

    if (stamp>s->epoch)
        return EC_DOMAIN;

    if (stamp<s->reset_epoch) {
        memset(
            out,0,
            s->values*sizeof(float)
        );

        return EC_OK;
    }

    const float *column=
        s->cells+(size_t)address*s->values;

    uint64_t steps=s->epoch-stamp;

    if (!steps) {
        memcpy(
            out,column,
            s->values*sizeof(float)
        );
    } else {
        for (unsigned i=0; i<s->values; ++i)
            out[i]=el_decay(column[i],steps);
    }

    return EC_OK;
}

int el_step(
    el_state *s,
    unsigned address,
    float retain,
    unsigned erase,
    unsigned write,
    const float *value,
    size_t value_count)
{
    if (!valid(s) || !value)
        return EC_INVALID;

    if (address>=s->keys ||
        value_count<s->values)
        return EC_RANGE;

    if ((retain!=0.0f &&
         retain!=0.5f &&
         retain!=1.0f) ||
        erase>1u || write>1u)
        return EC_DOMAIN;

    if (s->stamps[address]>s->epoch)
        return EC_DOMAIN;

    if (retain!=1.0f &&
        s->epoch==UINT64_MAX)
        return EL_EXHAUSTED;

    for (unsigned i=0; i<s->values; ++i)
        if (!isfinite(value[i]))
            return EC_DOMAIN;

    uint64_t next_epoch=s->epoch;
    uint64_t next_reset=s->reset_epoch;

    if (retain!=1.0f)
        ++next_epoch;

    if (retain==0.0f)
        next_reset=next_epoch;

    uint64_t stamp=s->stamps[address];

    float *column=
        s->cells+(size_t)address*s->values;

    /*
     * Bounded scratch, no heap.
     * Stage the addressed column before
     * publishing any state mutation.
     */

    float staged[EC_MAX_V];

    if (erase || stamp<next_reset) {
        memset(
            staged,0,
            s->values*sizeof(float)
        );
    } else {
        uint64_t steps=next_epoch-stamp;

        for (unsigned i=0; i<s->values; ++i)
            staged[i]=el_decay(
                column[i],steps
            );
    }

    if (write)
        for (unsigned i=0; i<s->values; ++i)
            staged[i]+=value[i];

    for (unsigned i=0; i<s->values; ++i)
        if (!isfinite(staged[i]))
            return EC_DOMAIN;

    memcpy(
        column,staged,
        s->values*sizeof(float)
    );

    s->stamps[address]=next_epoch;
    s->epoch=next_epoch;
    s->reset_epoch=next_reset;

    return EC_OK;
}
