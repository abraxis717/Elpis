#include "recurrent_binding_private.h"
#include "recurrent_candidates.h"

#include <math.h>
#include <string.h>

_Static_assert(
    sizeof(rc_candidate)==24,
    "candidate ABI"
);

_Static_assert(
    sizeof(rc_result)==800,
    "result ABI"
);

static int rc_validate_query(const rc_query *q)
{
    if (!q)
        return RC_INVALID;

    if (q->observed & 0xf000u)
        return RC_INVALID;

    for (unsigned l=0;l<RB_LANES;++l) {
        if ((q->observed&(1u<<l)) &&
            q->cell[l]>=RB_CELLS)
            return RC_INVALID;
    }

    for (unsigned d=0;d<2;++d) {
        if (q->predicted[d]&0xf000u)
            return RC_INVALID;

        if (q->predicted[d]&q->observed)
            return RC_INVALID;

        if (!isfinite(q->score[d]) ||
            q->score[d]<0.0f)
            return RC_NUMERICAL;

        if (q->predicted[d]) {
            if (!q->observed ||
                q->score[d]<=0.0f)
                return RC_INVALID;
        } else if (q->score[d]!=0.0f) {
            return RC_INVALID;
        }
    }

    return RC_OK;
}

int rc_construct(
    const rb_plane *plane,
    const ha_view *view,
    const rc_query *query,
    rc_result *out
)
{
    if (!plane || !view || !out)
        return RC_INVALID;

    int status=rc_validate_query(query);

    if (status!=RC_OK)
        return status;

    /*
     * Reuse the qualified binding view guard,
     * including on empty-prediction paths.
     *
     * The binding result is deliberately ignored.
     * This is constant-time view validation,
     * separate from predictive locus examinations.
     */
    status=rb_view_status(plane,view);

    if (status!=RB_OK)
        return status;

    rc_result result={0};

    const unsigned destinations=
        query->predicted[0] |
        query->predicted[1];

    if (!destinations) {
        result.disposition=RC_NO_PREDICTION;
        *out=result;
        return RC_OK;
    }

    /*
     * At most 12 observed cues, deduplicated
     * before destination resolution.
     */
    uint8_t cues[RB_LANES];
    unsigned cue_count=0;

    for (unsigned l=0;l<RB_LANES;++l) {
        if (!(query->observed&(1u<<l)))
            continue;

        const uint8_t cell=query->cell[l];
        unsigned i=0;

        while (i<cue_count && cues[i]!=cell)
            ++i;

        if (i==cue_count)
            cues[cue_count++]=cell;
    }

    rc_candidate staged[RC_MAX_LOCI];
    unsigned unique=0;

    memset(staged,0,sizeof(staged));

    for (unsigned lane=0;lane<RB_LANES;++lane) {
        const unsigned bit=1u<<lane;

        if (!(destinations&bit))
            continue;

        for (unsigned i=0;i<cue_count;++i) {
            rb_result binding;

            if (result.examined>=RC_MAX_LOCI)
                return RC_INVARIANT;

            ++result.examined;

            status=rb_resolve(
                plane,view,lane,cues[i],
                &binding
            );

            if (status==RB_ABSENT) {
                ++result.absent;
                continue;
            }

            if (status!=RB_OK)
                return status;

            ++result.resolved;

            unsigned k=0;

            while (k<unique &&
                   staged[k].address!=binding.address)
                ++k;

            if (k==unique) {
                if (unique>=RC_MAX_LOCI)
                    return RC_INVARIANT;

                staged[k].address=binding.address;
                ++unique;
            } else {
                ++result.duplicates;
            }

            rc_candidate *c=&staged[k];

            ++c->support;

            if (query->predicted[0]&bit) {
                c->bilateral=query->score[0];
                c->bilateral_lanes|=
                    (uint16_t)bit;
            }

            if (query->predicted[1]&bit) {
                c->triangular=query->score[1];
                c->triangular_lanes|=
                    (uint16_t)bit;
            }
        }
    }

    result.unique=unique;

    if (!unique) {
        result.disposition=
            RC_NO_RESIDENT_BINDING;

        *out=result;
        return RC_OK;
    }

    if (unique>RC_LIMIT) {
        result.disposition=
            RC_OVERFLOW_ABSTENTION;

        *out=result;
        return RC_OK;
    }

    /*
     * Canonical serialization by absolute logical
     * address, not geometric enumeration or rank.
     *
     * All candidates are retained.
     * This ordering is not a relevance tie-break.
     */
    for (unsigned i=1;i<unique;++i) {
        rc_candidate value=staged[i];
        unsigned j=i;

        while (j &&
               staged[j-1].address>value.address) {
            staged[j]=staged[j-1];
            --j;
        }

        staged[j]=value;
    }

    memcpy(
        result.candidate,
        staged,
        unique*sizeof(staged[0])
    );

    result.count=unique;
    result.disposition=RC_READY;

    *out=result;

    return RC_OK;
}
