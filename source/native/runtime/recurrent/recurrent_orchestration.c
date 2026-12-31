#include "recurrent_plane.h"
#include "recurrent_binding_private.h"
#include "recurrent_observation_conditioned.h"
#include "recurrent_transaction_private.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

static int cp_validate_query(
    const cp_query *q
);
static float cp_project(
    const float value[CP_V]
);
static int pp_select(
    const float score[CP_N],
    uint16_t observed,
    pp_domain *out
);
static int cr_activation(
    const rp_plane *p,
    const ha_view *view,
    const cp_query *query,
    float activation[RO_LANES],
    cr_metrics *metrics
);
static void rl_reset_fields(rp_plane *p);

static int cp_validate_query(
    const cp_query *q
)
{
    if (!q)
        return CP_INVALID;

    if (q->observed&0xf000u)
        return CP_RANGE;

    for (unsigned l=0;l<CP_N;++l)
        if ((q->observed&(1u<<l)) &&
            q->address[l]>=CP_K)
            return CP_RANGE;

    return CP_OK;
}

static float cp_project(
    const float value[CP_V]
)
{
    float sum=0.0f;

    for (unsigned j=0;j<CP_V;++j)
        sum+=fabsf(value[j]);

    float a=sum/(float)CP_V;

    return a>1.0f?1.0f:a;
}

static int pp_select(
    const float score[CP_N],
    uint16_t observed,
    pp_domain *out
)
{
    if (!score || !out)
        return PP_INVALID;

    if (observed&0xf000u)
        return PP_RANGE;

    pp_domain staged={0};

    /*
     * Validate the entire input before
     * publishing any result.
     */
    for (unsigned l=0;l<CP_N;++l)
        if (!isfinite(score[l]) ||
            score[l]<0.0f)
            return PP_NUMERICAL;

    for (unsigned l=0;l<CP_N;++l) {
        if (observed&(1u<<l))
            continue;

        float x=score[l];

        if (x==0.0f)
            continue;

        if (x>staged.score) {
            staged.score=x;
            staged.mask=(uint16_t)(1u<<l);
            staged.count=1u;
        } else if (x==staged.score) {
            staged.mask|=
                (uint16_t)(1u<<l);

            ++staged.count;
        }
    }

    memcpy(out,&staged,sizeof(staged));

    return PP_OK;
}

static int cr_activation(
    const rp_plane *p,
    const ha_view *view,
    const cp_query *query,
    float activation[RO_LANES],
    cr_metrics *metrics
) {
    int rc=rb_view_status(
        &p->binding,view
    );

    if (rc!=RB_OK)
        return RP_BINDING;

    for (unsigned l=0;l<RO_LANES;++l) {
        if (!(query->observed&(1u<<l)))
            continue;

        unsigned k=query->address[l];

        rb_result binding;

        rc=rb_resolve(
            &p->binding,view,l,k,&binding
        );

        ++metrics->binding_reads;

        if (rc==RB_ABSENT)
            continue;

        if (rc!=RB_OK)
            return RP_BINDING;

        const ro_workspace *w=&p->lane[l];

        if (
            w->state.cells!=w->cells ||
            w->state.stamps!=w->stamps ||
            w->state.keys!=RO_KEYS ||
            w->state.values!=RO_VALUES
        )
            return RP_STATE;

        float value[RO_VALUES];

        rc=el_read(
            &w->state,k,value,RO_VALUES
        );

        if (rc!=EC_OK)
            return RP_NUMERICAL;

        for (unsigned j=0;j<RO_VALUES;++j)
            if (!isfinite(value[j]))
                return RP_NUMERICAL;

        activation[l]=cp_project(value);

        if (!isfinite(activation[l]))
            return RP_NUMERICAL;

        metrics->eligible|=
            (uint16_t)(1u<<l);

        ++metrics->numerical_reads;
    }

    return RP_OK;
}



_Static_assert(
    RO_KEYS==60 && RO_VALUES==16 && RO_LANES==12,
    "Fixed recurrent workspace dimensions"
);

_Static_assert(
    RO_KEYS<=EC_MAX_K && RO_VALUES<=EC_MAX_V,
    "Fixed workspace within ERSA limits"
);

_Static_assert(
    sizeof(((ro_workspace *)0)->cells)
        /sizeof(float)==RO_KEYS*RO_VALUES,
    "Fixed cell backing extent"
);

_Static_assert(
    sizeof(((ro_workspace *)0)->stamps)
        /sizeof(uint64_t)==RO_KEYS,
    "Fixed timestamp backing extent"
);

_Static_assert(
    sizeof(ro_workspace)==4360,
    "Workspace ABI conservation"
);

_Static_assert(
    sizeof(rp_plane)==76048,
    "Recurrent plane ABI conservation"
);

static void rl_reset_fields(rp_plane *p)
{
    for (unsigned l=0;l<RO_LANES;++l) {
        ro_workspace *w=&p->lane[l];

        memset(w,0,sizeof(*w));

        for (unsigned k=0;k<RO_KEYS;++k)
            w->stamps[k]=1u;

        w->state.cells=w->cells;
        w->state.stamps=w->stamps;
        w->state.epoch=1u;
        w->state.reset_epoch=1u;
        w->state.keys=RO_KEYS;
        w->state.values=RO_VALUES;
    }

    memset(
        &p->association,0,
        sizeof(p->association)
    );
}

int rl_prepare_activate(
    const rp_plane *p,
    const ha_view *view
) {
    if(!p || !view)
        return RL_INVALID;

    if(p->binding.active)
        return RL_STATE;

    return rb_prepare_activate(
        &p->binding,view
    )==RB_OK ? RL_OK : RL_BINDING;
}

void rl_publish_activate(
    rp_plane *p,
    const ha_view *view
) {
    rb_publish_activate(&p->binding,view);
    rl_reset_fields(p);
}

int rl_activate(
    rp_plane *p,
    const ha_view *view
) {
    int rc=rl_prepare_activate(p,view);
    if(rc!=RL_OK)
        return rc;

    rl_publish_activate(p,view);
    return RL_OK;
}

int rl_prepare_sync(
    const rp_plane *p,
    const ha_view *view
) {
    if(!p || !view)
        return RL_INVALID;

    if(!p->binding.active)
        return RL_STATE;

    return rb_prepare_sync(
        &p->binding,view
    )==RB_OK ? RL_OK : RL_BINDING;
}

void rl_publish_sync(
    rp_plane *p,
    const ha_view *view
) {
    rb_publish_sync(&p->binding,view);
}

int rl_sync(
    rp_plane *p,
    const ha_view *view
) {
    int rc=rl_prepare_sync(p,view);
    if(rc!=RL_OK)
        return rc;

    rl_publish_sync(p,view);
    return RL_OK;
}

int rl_prepare_retire(const rp_plane *p)
{
    if(!p)
        return RL_INVALID;

    if(!p->binding.active)
        return RL_STATE;

    return rb_prepare_retire(
        &p->binding
    )==RB_OK ? RL_OK : RL_BINDING;
}

void rl_publish_retire(rp_plane *p)
{
    rb_publish_retire(&p->binding);

    /*
     * Preserve binding owner, epoch and revision floor.
     * Reset only the numerical and association state.
     */
    rl_reset_fields(p);
}

int rl_retire(rp_plane *p)
{
    int rc=rl_prepare_retire(p);
    if(rc!=RL_OK)
        return rc;

    rl_publish_retire(p);
    return RL_OK;
}

int cr_observe(
    rp_plane *p,
    const ha_view *view,
    const cr_event *event,
    cr_metrics *out
) {
    if (!p || !view || !event || !out)
        return CR_INVALID;

    const cr_event q=*event;
    const ro_observation *o=&q.observation;

    if (o->lane>=RO_LANES ||
        o->cell>=RO_KEYS)
        return CR_INVALID;

    if (q.association_retain!=0.5f &&
        q.association_retain!=1.0f)
        return CR_INVALID;

    if (q.co_observed.observed&~0xfffu)
        return CR_INVALID;

    if (!(q.co_observed.observed&
        (1u<<o->lane)))
        return CR_INVALID;

    if (q.co_observed.address[o->lane]
        !=o->cell)
        return CR_INVALID;

    for (unsigned l=0;l<RO_LANES;++l) {
        if ((q.co_observed.observed&
             (1u<<l)) &&
            q.co_observed.address[l]>=RO_KEYS)
            return CR_INVALID;
    }

    if (rb_view_status(
        &p->binding,view
    )!=RB_OK)
        return CR_BINDING;

    ro_workspace *w=&p->lane[o->lane];

    if (w->state.cells!=w->cells ||
        w->state.stamps!=w->stamps ||
        w->state.keys!=RO_KEYS ||
        w->state.values!=RO_VALUES)
        return CR_STATE;

    rb_entry *entry=
        &p->binding.entries[o->lane][o->cell];

    ros_backup backup;

    ros_capture(
        w,entry,o->cell,&backup
    );

    ro_diagnostic diagnostic={0};

    int rc=ro_observe_conditioned(
        p->lane,
        &p->binding,
        view,
        o,
        &diagnostic
    );

    if (rc!=RO_OK) {
        ros_restore(
            w,entry,o->cell,&backup
        );

        return CR_OBSERVATION;
    }

    cr_metrics staged={0};

    /*
     * Write-disabled operations are numerical
     * maintenance, not associative evidence.
     *
     * Neither reinforcement nor associative
     * time advancement occurs in this arm.
     */

    if (!o->write) {
        *out=staged;
        return CR_OK;
    }

    float activation[RO_LANES]={0};

    rc=cr_activation(
        p,
        view,
        &q.co_observed,
        activation,
        &staged
    );

    if (rc!=RP_OK) {
        ros_restore(
            w,entry,o->cell,&backup
        );

        return CR_ACTIVATION;
    }

    /*
     * The newly observed target must resolve
     * after the conditioned numerical update.
     */

    if (!(staged.eligible&(1u<<o->lane))) {
        ros_restore(
            w,entry,o->cell,&backup
        );

        return CR_ACTIVATION;
    }

    hg_state association;

    memcpy(
        &association,
        &p->association,
        sizeof(association)
    );

    rc=hg_step(
        &association,
        activation,
        q.association_retain
    );

    if (rc!=0) {
        ros_restore(
            w,entry,o->cell,&backup
        );

        return CR_ASSOCIATION;
    }

    /*
     * No fallible operation follows this
     * publication boundary.
     */

    memcpy(
        &p->association,
        &association,
        sizeof(association)
    );

    staged.reinforced=1u;
    *out=staged;

    return CR_OK;
}

int rp_predict(
    const rp_plane *p,
    const ha_view *view,
    const cp_query *query,
    rp_result *out
) {
    if (!p || !view || !query || !out)
        return RP_INVALID;

    if (cp_validate_query(query)!=CP_OK)
        return RP_INVALID;

    rp_result staged={0};
    staged.observed=query->observed;

    float activation[RO_LANES]={0};
    cr_metrics metrics={0};

    int rc=cr_activation(
        p,view,query,activation,&metrics
    );

    if (rc!=RP_OK)
        return rc;

    staged.eligible=metrics.eligible;
    staged.numerical_reads=metrics.numerical_reads;
    staged.binding_reads=metrics.binding_reads;

    rc_query candidate_query={0};

    candidate_query.observed=
        staged.eligible;

    for (unsigned l=0;l<RO_LANES;++l)
        if (staged.eligible&(1u<<l))
            candidate_query.cell[l]=
                query->address[l];

    /*
     * No eligible observations:
     * do not consult the associative field.
     * Delegate the empty-candidate result
     * to the existing candidate authority.
     */
    if (staged.eligible!=0) {
        for (unsigned d=0;d<2;++d) {
            float score[RO_LANES];

            rc=hg_readout(
                &p->association,
                activation,d,score
            );

            if (rc!=HG_OK)
                return RP_NUMERICAL;

            /*
             * Original observed mask,
             * not residency-filtered mask.
             */
            for (
                unsigned l=0;
                l<RO_LANES;++l
            )
                if (
                    query->observed&
                    (1u<<l)
                )
                    score[l]=0.0f;

            pp_domain domain={0};

            rc=pp_select(
                score,
                query->observed,
                &domain
            );

            if (rc!=PP_OK)
                return RP_PROPOSAL;

            candidate_query.predicted[d]=
                domain.mask;

            candidate_query.score[d]=
                domain.score;
        }
    }

    rc=rc_construct(
        &p->binding,
        view,
        &candidate_query,
        &staged.candidates
    );

    if (rc!=RC_OK)
        return RP_CANDIDATE;

    memcpy(out,&staged,sizeof(staged));

    return RP_OK;
}
