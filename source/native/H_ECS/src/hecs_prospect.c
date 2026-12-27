#include "hecs_prospect.h"

#include <math.h>
#include <string.h>

static int revision_equal(
    const hecs_revision *a,
    const hecs_revision *b)
{
    return
        a->owner==b->owner &&
        a->schema==b->schema &&
        a->incarnation==b->incarnation &&
        a->revision==b->revision;
}

static int key_valid(
    const hecs_prospect_key *key)
{
    return key &&
           key->observation!=0 &&
           key->objective!=0;
}

static hecs_status bounded_view(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    const hecs_limits *requested,
    hecs_publication *view)
{
    hecs_status status;

    if(!slot || !expected ||
       !requested || !view)
        return HECS_INVALID;

    status=hecs_slot_view(
        slot,expected,view);

    if(status!=HECS_OK)
        return status;

    if(!isfinite(requested->state_limit) ||
       !isfinite(requested->action_limit) ||
       requested->state_limit<=0. ||
       requested->action_limit<=0. ||
       requested->max_transitions==0)
        return HECS_INVALID;

    /*
     * A request may narrow the publication
     * envelope, but never expand it.
     */

    if(requested->state_limit>
            view->limits.state_limit ||
       requested->action_limit>
            view->limits.action_limit ||
       requested->max_transitions>
            view->limits.max_transitions)
        return HECS_BUDGET;

    return HECS_OK;
}

hecs_status hecs_prospect_forecast(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    uint64_t observation,
    const hecs_state *initial,
    double action,
    const hecs_limits *limits,
    hecs_forecast_result *out)
{
    hecs_publication view;
    hecs_forecast_result staged;
    hecs_status status;

    if(!initial || !out ||
       observation==0)
        return HECS_INVALID;

    status=bounded_view(
        slot,expected,limits,&view);

    if(status!=HECS_OK)
        return status;

    memset(&staged,0,sizeof(staged));

    status=hecs_predict(
        &view.bank,
        initial,
        action,
        limits,
        &staged.state);

    if(status!=HECS_OK)
        return status;

    staged.bank=*expected;
    staged.observation=observation;

    *out=staged;

    return HECS_OK;
}

hecs_status hecs_prospect_dense(
    const hecs_bank_slot *slot,
    const hecs_prospect_request *request,
    const hecs_plan *plan,
    hecs_proposal *out)
{
    hecs_publication view;
    hecs_proposal staged;
    hecs_status status;

    if(!request || !plan || !out ||
       !key_valid(&request->key))
        return HECS_INVALID;

    status=bounded_view(
        slot,
        &request->key.bank,
        &request->limits,
        &view);

    if(status!=HECS_OK)
        return status;

    memset(&staged,0,sizeof(staged));

    status=hecs_evaluate(
        &view.bank,
        &request->initial,
        &request->objective,
        &request->limits,
        plan,
        &staged.result);

    if(status!=HECS_OK &&
       status!=HECS_ABSTAIN)
        return status;

    staged.key=request->key;
    staged.status=status;

    *out=staged;

    return status;
}

hecs_status hecs_prospect_compact(
    const hecs_bank_slot *slot,
    const hecs_prospect_request *request,
    const hecs_compact_plan *plan,
    hecs_proposal *out)
{
    hecs_publication view;
    hecs_proposal staged;
    hecs_status status;

    if(!request || !plan || !out ||
       !key_valid(&request->key))
        return HECS_INVALID;

    status=bounded_view(
        slot,
        &request->key.bank,
        &request->limits,
        &view);

    if(status!=HECS_OK)
        return status;

    memset(&staged,0,sizeof(staged));

    status=hecs_evaluate_compact(
        &view.bank,
        &request->initial,
        &request->objective,
        &request->limits,
        plan,
        &staged.result);

    if(status!=HECS_OK &&
       status!=HECS_ABSTAIN)
        return status;

    staged.key=request->key;
    staged.status=status;

    *out=staged;

    return status;
}

hecs_status hecs_proposal_check(
    const hecs_bank_slot *slot,
    const hecs_prospect_key *current,
    const hecs_proposal *proposal)
{
    hecs_status status;

    if(!slot || !proposal ||
       !key_valid(current) ||
       !key_valid(&proposal->key))
        return HECS_INVALID;

    status=hecs_revision_check(
        slot,&current->bank);

    if(status!=HECS_OK)
        return status;

    if(!revision_equal(
            &current->bank,
            &proposal->key.bank) ||
       current->observation!=
            proposal->key.observation ||
       current->objective!=
            proposal->key.objective)
        return HECS_INVALID;

    if(proposal->status==HECS_ABSTAIN)
        return HECS_ABSTAIN;

    if(proposal->status!=HECS_OK ||
       proposal->result.selected==UINT32_MAX ||
       !isfinite(proposal->result.action) ||
       !isfinite(proposal->result.cost))
        return HECS_INVALID;

    return HECS_OK;
}
