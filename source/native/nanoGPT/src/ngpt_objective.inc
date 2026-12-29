#include "../include/ngpt_objective.h"
#include <string.h>

int ngo_validate(const ngo_objective *o)
{
    if(!o || o->abi!=NGO_ABI ||
       o->kind<NGO_OBSERVE_RESIDENT ||
       o->kind>NGO_ABSTAIN ||
       o->initial_sheet>=3 ||
       o->max_arcs>NGO_MAX_WORD ||
       (o->required_op!=NGO_ANY &&
        o->required_op>=6) ||
       o->axis>=6 ||
       o->polarity>=2)
        return NGO_INVALID;

    if(o->kind==NGO_OBSERVE_RESIDENT &&
       o->target_code==NGO_ANY)
        return NGO_INVALID;

    if(o->kind==NGO_MATCH_TRANSPORT &&
       o->required_op==NGO_ANY)
        return NGO_INVALID;

    return NGO_OK;
}

static int valid_candidate(const ngo_candidate *c)
{
    const uint32_t mask=
        NGO_RESIDENT|NGO_COMMITTED|
        NGO_PROGRESS|NGO_ADJACENT;

    if(c->op>=6 ||
       c->length>NGO_MAX_WORD ||
       (c->flags&~mask) ||
       c->reserved!=0)
        return 0;

    if((c->flags&NGO_COMMITTED) &&
       !(c->flags&NGO_RESIDENT))
        return 0;

    if((c->flags&NGO_PROGRESS) &&
       c->progress<=0)
        return 0;

    if((c->flags&NGO_ADJACENT) &&
       c->length!=1)
        return 0;

    if(c->length==0 &&
       (c->first_arc!=NGO_ANY || c->op!=0))
        return 0;

    if(c->length!=0 &&
       c->first_arc==NGO_ANY)
        return 0;

    return 1;
}

static int eligible(
    const ngo_objective *o,
    const ngo_candidate *c)
{
    if(c->length>o->max_arcs)
        return 0;

    if(o->target_code!=NGO_ANY &&
       c->code!=o->target_code)
        return 0;

    if(o->required_op!=NGO_ANY &&
       c->op!=o->required_op)
        return 0;

    switch(o->kind){
        case NGO_OBSERVE_RESIDENT:
            return
                (c->flags&
                 (NGO_RESIDENT|NGO_COMMITTED))==
                (NGO_RESIDENT|NGO_COMMITTED) &&
                c->length==0;

        case NGO_SELECT_ADJACENT:
            return
                (c->flags&
                 (NGO_RESIDENT|NGO_COMMITTED|
                  NGO_ADJACENT))==
                (NGO_RESIDENT|NGO_COMMITTED|
                 NGO_ADJACENT);

        case NGO_APPROACH_ANCHOR:
            return
                (c->flags&NGO_PROGRESS)!=0 &&
                c->length>0;

        case NGO_MATCH_TRANSPORT:
            return 1;

        default:
            return 0;
    }
}

/*
 * Deterministic ordering independent of input
 * enumeration, except for identical candidate facts.
 *
 * Anchor progress is relevant only to an anchor
 * objective. Other objectives minimize word length.
 */
static int better(
    const ngo_objective *o,
    const ngo_candidate *a,
    const ngo_candidate *b)
{
    if(o->kind==NGO_APPROACH_ANCHOR &&
       a->progress!=b->progress)
        return a->progress>b->progress;

    if(a->length!=b->length)
        return a->length<b->length;

    if(a->code!=b->code)
        return a->code<b->code;

    if(a->first_arc!=b->first_arc)
        return a->first_arc<b->first_arc;

    if(a->op!=b->op)
        return a->op<b->op;

    if(a->vertex!=b->vertex)
        return a->vertex<b->vertex;

    if(a->flags!=b->flags)
        return a->flags<b->flags;

    return a->progress<b->progress;
}

int ngo_select(
    const ngo_objective *o,
    const ngo_candidate *c,
    uint32_t count,
    ngo_selection *out)
{
    ngo_selection next;

    if(!out || ngo_validate(o)!=NGO_OK ||
       count>NGO_MAX_CANDIDATES ||
       (count!=0 && !c))
        return NGO_INVALID;

    memset(&next,0,sizeof(next));

    next.selected_index=NGO_ANY;
    next.outcome=NGO_NO_ELIGIBLE;

    if(o->kind==NGO_ABSTAIN){
        next.outcome=NGO_EXPLICIT_ABSTENTION;
        *out=next;
        return NGO_OK;
    }

    for(uint32_t i=0;i<count;++i){
        if(!valid_candidate(&c[i]))
            return NGO_INVALID;

        ++next.examined;

        if(!eligible(o,&c[i]))
            continue;

        ++next.eligible;

        if(next.selected_index==NGO_ANY ||
           better(o,&c[i],&next.candidate)){
            next.selected_index=i;
            next.candidate=c[i];
        }
    }

    if(next.selected_index!=NGO_ANY)
        next.outcome=NGO_SELECTED;

    *out=next;
    return NGO_OK;
}
