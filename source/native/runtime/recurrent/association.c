#include "association.h"
#include "association_incidence.h"
#include "ersa_lazy.h"
#include <math.h>
#include <stddef.h>
#include <string.h>

_Static_assert(sizeof(hg_state)==616,"HG ABI");
_Static_assert(sizeof(hg_masks)==100,"Mask ABI");
_Static_assert(sizeof(hg_incident)==120,"Incidence ABI");

static int hg_validate(
    const float a[HG_N],
    float retain
)
{
    if (!a)
        return HG_INVALID;

    if (!(retain==0.5f || retain==1.0f))
        return HG_RANGE;

    for (unsigned l=0;l<HG_N;++l)
        if (!isfinite(a[l]) ||
            a[l]<0.0f || a[l]>1.0f)
            return HG_RANGE;

    return HG_OK;
}

static float hg_product(
    uint16_t mask,
    const float a[HG_N]
)
{
    float x[3];
    unsigned n=0;
    unsigned bits=mask;

    while (bits) {
        unsigned l=(unsigned)__builtin_ctz(bits);
        x[n++]=a[l];
        bits&=bits-1u;
    }

    for (unsigned i=1;i<n;++i) {
        float v=x[i];
        unsigned j=i;

        while (j && x[j-1]>v) {
            x[j]=x[j-1];
            --j;
        }

        x[j]=v;
    }

    float p=1.0f;

    for (unsigned i=0;i<n;++i)
        p*=x[i];

    return p;
}

static float hg_decay(float x,uint64_t n)
{
    return el_decay(x,n);
}

static float hg_logical(
    const hg_state *s,
    unsigned j
)
{
    return hg_decay(
        s->weight[j],
        s->half_epoch-s->stamp[j]
    );
}

int hg_step(
    hg_state *s,
    const float a[HG_N],
    float retain
)
{
    if (!s)
        return HG_INVALID;

    int rc=hg_validate(a,retain);

    if (rc!=HG_OK)
        return rc;

    if (s->tick==UINT64_MAX)
        return HG_EXHAUSTED;

    if (retain==0.5f &&
        s->half_epoch==UINT64_MAX)
        return HG_EXHAUSTED;

    uint16_t active=0;

    for (unsigned l=0;l<HG_N;++l)
        if (a[l]>0.0f)
            active|=(uint16_t)(1u<<l);

    ++s->tick;

    if (retain==0.5f)
        ++s->half_epoch;

    /*
     * Inspect bounded incidence.
     * Materialize only reinforced associations.
     */
    for (unsigned j=0;j<HG_M;++j) {
        uint16_t mask=hg_masks[j];

        if ((mask&active)!=mask)
            continue;

        float reinforcement=
            0.125f*hg_product(mask,a);

        if (reinforcement==0.0f)
            continue;

        float old=hg_logical(s,j);
        float next=old+reinforcement;

        s->weight[j]=
            next>1.0f?1.0f:next;

        s->stamp[j]=s->half_epoch;
    }

    return HG_OK;
}

int hg_readout(
    const hg_state *s,
    const float a[HG_N],
    unsigned triangular,
    float out[HG_N]
)
{
    if (!s || !out)
        return HG_INVALID;

    if (triangular>1u)
        return HG_RANGE;

    int rc=hg_validate(a,1.0f);

    if (rc!=HG_OK)
        return rc;

    float result[HG_N]={0};

    for (unsigned l=0;l<HG_N;++l) {
        float terms[5];
        uint16_t bit=(uint16_t)(1u<<l);

        for (unsigned k=0;k<5u;++k) {
            unsigned j=hg_incident[triangular][l][k];

            float cue=hg_product(
                (uint16_t)(hg_masks[j]^bit),a
            );

            /*
             * Zero conditional contribution does
             * not require materializing decay.
             * Strengths are finite and nonnegative.
             */
            terms[k]=cue==0.0f
                ? 0.0f
                : hg_logical(s,j)*cue;
        }

        for (unsigned i=1;i<5u;++i) {
            float v=terms[i];
            unsigned j=i;

            while (j && terms[j-1]>v) {
                terms[j]=terms[j-1];
                --j;
            }

            terms[j]=v;
        }

        for (unsigned i=0;i<5u;++i)
            result[l]+=terms[i];
    }

    memcpy(out,result,sizeof(result));

    return HG_OK;
}

