#include "../include/ngpt_governor.h"
#include <string.h>

/*
 * Construct and resolve a word internally.
 * No caller-supplied transport labels.
 */
static int ngov_resolve(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const ngo_objective *objective,
    const uint32_t *arcs,
    uint32_t length,
    m0_route *route)
{
    const m0_request word={
        M0_ABI,M0_M,
        objective->origin_code,
        objective->initial_sheet,
        length,arcs
    };

    return gm_owner_resolve_word(
        r,snapshot,&word,route);
}

static int ngov_observe(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const ngo_objective *objective,
    const eve_locator *locator,
    const eve_key *key,
    const uint32_t *arcs,
    uint32_t length,
    m0_view *view)
{
    const m0_request word={
        M0_ABI,M0_M,
        objective->origin_code,
        objective->initial_sheet,
        length,arcs
    };

    return ngpt_address_read(
        r,snapshot,locator,key,&word,view);
}

int ngpt_governor_construct(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const ngo_objective *objective,
    const eve_key *key,
    ngpt_governor_proposal *out)
{
    if(!r || !snapshot || !out ||
       ngo_validate(objective)!=NGO_OK)
        return CT_INVALID;

    const uint32_t kind=objective->kind;

    if((kind==NGO_OBSERVE_RESIDENT ||
        kind==NGO_SELECT_ADJACENT ||
        kind==NGO_MATCH_TRANSPORT) && !key)
        return CT_INVALID;

    int rc=gm_governor_validate_snapshot(r,snapshot);

    if(rc)return rc;

    ngpt_governor_proposal next;

    memset(&next,0,sizeof(next));

    next.origin_code=objective->origin_code;
    next.initial_sheet=objective->initial_sheet;

    ngo_candidate candidates[NGO_MAX_CANDIDATES];

    memset(candidates,0,sizeof(candidates));

    uint32_t count=0;

    /*
     * A direct observation is an empty word
     * rooted at the requested resident CGC.
     */
    if(kind==NGO_OBSERVE_RESIDENT){
        if(objective->origin_code!=objective->target_code)
            return CT_INVALID;

        eve_locator locator;
        m0_view view;

        rc=gm_resident_locator(
            r,snapshot,objective->target_code,
            &locator);

        if(rc)return rc;

        rc=ngov_observe(
            r,snapshot,objective,&locator,key,
            NULL,0,&view);

        if(rc)return rc;

        candidates[0]=(ngo_candidate){
            view.route.code,
            view.route.vertex,
            NGO_ANY,0,view.route.op,
            NGO_RESIDENT|NGO_COMMITTED,0,0
        };

        count=1;

        next.route=view.route;
        next.locator=view.locator;

        memcpy(next.row,view.row,sizeof(next.row));

        next.committed=1;
    }

    /*
     * Discover actual owner-resident neighbors.
     * Resolve each physical arc independently.
     *
     * The selected endpoint is subsequently
     * checked against committed evidence.
     */
    else if(kind==NGO_SELECT_ADJACENT ||
            kind==NGO_MATCH_TRANSPORT){

        gm_neighbor_view neighbors;

        rc=gm_resident_neighbors(
            r,snapshot,objective->origin_code,
            &neighbors);

        if(rc)return rc;

        if(neighbors.count>NGO_MAX_CANDIDATES)
            return CT_INVARIANT;

        m0_view views[NGO_MAX_CANDIDATES];

        if(objective->max_arcs!=0){
            for(uint32_t i=0;i<neighbors.count;++i){

                const gm_resident_candidate *n=
                    &neighbors.candidates[i];

                if(objective->target_code!=NGO_ANY &&
                   objective->target_code!=n->code)
                    continue;

                m0_route route;

                rc=ngov_resolve(
                    r,snapshot,objective,&n->arc,
                    1,&route);

                if(rc)return rc;

                if(route.code!=n->code ||
                   route.vertex!=n->vertex)
                    return CT_INVARIANT;

                if(objective->required_op!=NGO_ANY &&
                   objective->required_op!=route.op)
                    continue;

                /*
                 * Only a successful committed read
                 * can set NGO_COMMITTED.
                 *
                 * Refusals propagate fail-closed;
                 * no unknown status is interpreted
                 * as missing evidence.
                 */
                rc=ngov_observe(
                    r,snapshot,objective,
                    &n->locator,key,&n->arc,1,
                    &views[count]);

                if(rc)return rc;

                const m0_view *v=&views[count];

                if(v->route.code!=route.code ||
                   v->route.vertex!=route.vertex ||
                   v->route.op!=route.op ||
                   v->route.sheet!=route.sheet)
                    return CT_INVARIANT;

                candidates[count]=(ngo_candidate){
                    route.code,route.vertex,
                    n->arc,1,route.op,
                    NGO_RESIDENT|
                    NGO_COMMITTED|
                    NGO_ADJACENT,
                    0,0
                };

                ++count;
            }
        }

        rc=ngo_select(
            objective,candidates,count,
            &next.selection);

        if(rc!=NGO_OK)return CT_INVARIANT;

        if(next.selection.outcome==NGO_SELECTED){
            const uint32_t i=
                next.selection.selected_index;

            if(i>=count)return CT_INVARIANT;

            next.route=views[i].route;
            next.locator=views[i].locator;
            next.length=1;
            next.arcs[0]=candidates[i].first_arc;
            next.committed=1;

            memcpy(next.row,views[i].row,
                   sizeof(next.row));
        }

        *out=next;
        return 0;
    }

    /*
     * Anchor-directed words are geometry-only
     * proposals. No resident state is assumed.
     */
    else if(kind==NGO_APPROACH_ANCHOR){

        gm_anchor_route anchor;

        rc=gm_owner_anchor_word(
            r,snapshot,
            objective->origin_code,
            objective->axis,
            objective->polarity,
            objective->max_arcs,
            &anchor);

        if(rc)return rc;

        if(anchor.length>objective->max_arcs ||
           anchor.length>NGO_MAX_WORD)
            return CT_INVARIANT;

        if(anchor.length!=0){

            rc=ngov_resolve(
                r,snapshot,objective,
                anchor.arcs,anchor.length,
                &next.route);

            if(rc)return rc;

            if(next.route.vertex!=anchor.endpoint)
                return CT_INVARIANT;

            candidates[0]=(ngo_candidate){
                next.route.code,
                next.route.vertex,
                anchor.arcs[0],
                anchor.length,
                next.route.op,
                NGO_PROGRESS,
                (int32_t)anchor.length,
                0
            };

            count=1;

            next.length=anchor.length;

            memcpy(
                next.arcs,anchor.arcs,
                anchor.length*sizeof(uint32_t)
            );
        }
    }

    rc=ngo_select(
        objective,candidates,count,
        &next.selection);

    if(rc!=NGO_OK)return CT_INVARIANT;

    /*
     * Abstention publishes no residual route,
     * locator or numerical payload.
     */
    if(next.selection.outcome!=NGO_SELECTED){
        const ngo_selection selection=next.selection;

        memset(&next,0,sizeof(next));

        next.selection=selection;
        next.origin_code=objective->origin_code;
        next.initial_sheet=objective->initial_sheet;
    }

    *out=next;
    return 0;
}


/*
 * Explicit multi-arc transformation objective.
 * No caller-supplied physical word.
 *
 * Search scratch is caller-owned.
 * Proposal and search result publish only on success.
 * Resource-limit outcomes remain distinguishable.
 */
int ngpt_governor_construct_lifted(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const ngo_objective *objective,
    const eve_key *key,
    uint32_t max_states,
    uint32_t max_examined_arcs,
    gms_workspace *workspace,
    gms_result *search_out,
    ngpt_governor_proposal *out)
{
    if(!r||!snapshot||!objective||!key||
       !workspace||!search_out||!out||
       ngo_validate(objective)!=NGO_OK||
       objective->kind!=NGO_MATCH_TRANSPORT||
       objective->target_code==NGO_ANY)
        return CT_INVALID;

    const gms_request request={
        objective->origin_code,
        objective->target_code,
        objective->initial_sheet,
        objective->required_op,
        objective->max_arcs,
        max_states,
        max_examined_arcs
    };

    gms_result search;

    int rc=gm_owner_search(
        r,snapshot,&request,workspace,&search
    );

    if(rc)return rc;

    ngpt_governor_proposal next;

    memset(&next,0,sizeof(next));

    next.origin_code=objective->origin_code;
    next.initial_sheet=objective->initial_sheet;

    if(search.outcome!=GMS_FOUND){

        rc=ngo_select(
            objective,NULL,0,&next.selection
        );

        if(rc!=NGO_OK)return CT_INVARIANT;

        *search_out=search;
        *out=next;
        return 0;
    }

    eve_locator locator;

    rc=gm_resident_locator(
        r,snapshot,search.route.code,&locator
    );

    if(rc)return rc;

    const m0_request word={
        M0_ABI,M0_M,
        objective->origin_code,
        objective->initial_sheet,
        search.length,search.arcs
    };

    m0_view view;

    rc=ngpt_address_read(
        r,snapshot,&locator,key,&word,&view
    );

    if(rc)return rc;

    if(view.route.code!=search.route.code||
       view.route.vertex!=search.route.vertex||
       view.route.op!=search.route.op||
       view.route.sheet!=search.route.sheet)
        return CT_INVARIANT;

    ngo_candidate candidate={
        .code=search.route.code,
        .vertex=search.route.vertex,
        .first_arc=search.length?
            search.arcs[0]:NGO_ANY,
        .length=search.length,
        .op=search.route.op,
        .flags=NGO_RESIDENT|NGO_COMMITTED,
        .progress=0,
        .reserved=0
    };

    if(search.length==1)
        candidate.flags|=NGO_ADJACENT;

    rc=ngo_select(
        objective,&candidate,1,&next.selection
    );

    if(rc!=NGO_OK||
       next.selection.outcome!=NGO_SELECTED)
        return CT_INVARIANT;

    next.route=view.route;
    next.length=search.length;
    next.committed=1;

    memcpy(next.arcs,search.arcs,
           search.length*sizeof(uint32_t));

    memcpy(next.row,view.row,sizeof(next.row));

    next.locator=view.locator;

    *search_out=search;
    *out=next;

    return 0;
}


#include "../../GPTMonodromy/src/gm_intervention.inc"

int ngpt_governor_intervention(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const eve_key *key,
    const ngpt_governor_proposal *proposal,
    gmi_prediction *out)
{
    if(!r||!snapshot||!key||!proposal||!out||
       proposal->selection.outcome!=NGO_SELECTED||
       proposal->committed!=1||
       proposal->length>NGO_MAX_WORD||
       proposal->initial_sheet>=3||
       proposal->route.op>=6)
        return CT_INVALID;

    int rc=gm_governor_validate_snapshot(
        r,snapshot
    );

    if(rc)return rc;

    const m0_request word={
        M0_ABI,M0_M,
        proposal->origin_code,
        proposal->initial_sheet,
        proposal->length,
        proposal->arcs
    };

    m0_view observed;

    rc=ngpt_address_read(
        r,snapshot,
        &proposal->locator,key,
        &word,&observed
    );

    if(rc)return rc;

    if(observed.route.code!=proposal->route.code||
       observed.route.vertex!=proposal->route.vertex||
       observed.route.sheet!=proposal->route.sheet||
       observed.route.op!=proposal->route.op||
       memcmp(observed.row,proposal->row,
              sizeof(observed.row)))
        return CT_STALE;

    double row[3];
    double slow[CGR_PARAMS];
    double fast[CGR_PARAMS];

    eve_locator locator;

    rc=ct_read(
        r,snapshot,observed.route.code,
        row,3,slow,fast,&locator
    );

    if(rc)return rc;

    if(memcmp(row,observed.row,sizeof(row)))
        return CT_INVARIANT;

    gmi_prediction next;

    rc=gmi_evaluate(
        slow,row,observed.route.op,&next
    );

    if(rc!=GMI_OK)
        return CT_INVARIANT;

    *out=next;

    return 0;
}


/*
 * Score a closed-word numerical objective.
 * Candidate eligibility is not execution authority.
 * Identity supplies the abstention baseline.
 */
extern int gm_owner_charge_selector_predictions(
    const ct_runtime *,uint32_t);

int ngpt_governor_select_intervention(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const eve_key *key,
    const ngpt_governor_proposal *origin,
    uint32_t eligible_mask,
    double min_improvement,
    ngpt_intervention_selection *out)
{
    if(!r||!snapshot||!key||!origin||!out||
       !(eligible_mask&1u)||
       (eligible_mask&~63u)||
       !isfinite(min_improvement)||
       min_improvement<0.0||
       origin->selection.outcome!=NGO_SELECTED||
       origin->committed!=1||
       origin->length!=0||
       origin->route.op!=0||
       origin->initial_sheet>=3||
       origin->route.code!=origin->origin_code)
        return CT_INVALID;

    int rc=gm_governor_validate_snapshot(
        r,snapshot
    );

    if(rc)return rc;

    const m0_request word={
        M0_ABI,M0_M,
        origin->origin_code,
        origin->initial_sheet,
        0,NULL
    };

    m0_view observed;

    rc=ngpt_address_read(
        r,snapshot,&origin->locator,
        key,&word,&observed
    );

    if(rc)return rc;

    if(observed.route.code!=origin->route.code||
       observed.route.vertex!=origin->route.vertex||
       observed.route.sheet!=origin->route.sheet||
       observed.route.op!=origin->route.op||
       memcmp(observed.row,origin->row,
              sizeof(observed.row)))
        return CT_STALE;

    double row[3];
    double slow[CGR_PARAMS];
    double fast[CGR_PARAMS];

    eve_locator locator;

    rc=ct_read(
        r,snapshot,observed.route.code,
        row,3,slow,fast,&locator
    );

    if(rc)return rc;

    if(memcmp(row,observed.row,sizeof(row)))
        return CT_INVARIANT;


    /*
     * Reserve one immediate prediction per eligible op
     * and one prospective prediction per nonidentity op.
     */
    uint32_t eligible_count=0;

    for(uint32_t op=0;op<6u;++op){
        if(eligible_mask&(1u<<op))
            ++eligible_count;
    }

    rc=gm_owner_charge_selector_predictions(
        r,2u*eligible_count-1u
    );

    if(rc)return rc;

    ngpt_intervention_selection next;

    memset(&next,0,sizeof(next));

    next.eligible_mask=eligible_mask;

    gmi_prediction baseline={0};
    double best_prospective=0.0;

    for(uint32_t op=0;op<6;++op){
        if(!(eligible_mask&(1u<<op)))
            continue;

        gmi_prediction candidate;

        rc=gmi_evaluate(
            slow,row,op,&candidate
        );

        if(rc!=GMI_OK)return CT_INVARIANT;

        next.energies[op]=candidate.energy;
        ++next.evaluated;

        if(op==0){
            baseline=candidate;
            next.baseline_energy=candidate.energy;
            next.selected_energy=candidate.energy;
            next.prediction=candidate;
        }else{
            if(!gmi_row_nonexpanding(
                row,candidate.prediction))
                continue;

            if(!(baseline.energy-candidate.energy>
                 min_improvement))
                continue;

            double prospective;

            rc=gmi_prospective_energy(
                slow,&candidate,&prospective
            );

            /*
             * A nonfinite prospective row is not an
             * admissible refinement.
             */
            if(rc==GMI_NONFINITE)continue;
            if(rc!=GMI_OK)return CT_INVARIANT;

            if(!(baseline.energy-prospective>
                 min_improvement))
                continue;

            if(next.selected_op==0 ||
               prospective<best_prospective){
                best_prospective=prospective;
                next.selected_op=op;
                next.selected_energy=candidate.energy;
                next.prediction=candidate;
            }
        }
    }

    if(next.selected_op!=0 &&
       next.baseline_energy-next.selected_energy
           >min_improvement){
        next.outcome=NGI_SELECTED;
    }else{
        next.outcome=NGI_ABSTAIN;
        next.selected_op=0;
        next.selected_energy=next.baseline_energy;
        next.prediction=baseline;
    }

    *out=next;
    return 0;
}
