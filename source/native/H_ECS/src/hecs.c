#include "hecs.h"

#include <math.h>
#include <string.h>

uint32_t hecs_abi_version(void)
{
    return HECS_ABI_VERSION;
}

size_t hecs_coefficient_count(hecs_family family)
{
    switch(family){
    case HECS_AFFINE: return 8;
    case HECS_QUADRATIC: return 20;
    case HECS_CUBIC_SHARED: return 30;
    case HECS_CUBIC_INDEPENDENT: return 40;
    default: return 0;
    }
}

hecs_status hecs_validate(const hecs_bank *bank)
{
    size_t n,i;

    if(!bank || !bank->coefficients)
        return HECS_INVALID;

    n=hecs_coefficient_count(bank->family);

    if(!n || bank->count!=n)
        return HECS_INVALID;

    for(i=0;i<n;i++)
        if(!isfinite(bank->coefficients[i]))
            return HECS_NONFINITE;

    return HECS_OK;
}

static int valid_limits(const hecs_limits *l)
{
    return l &&
        isfinite(l->state_limit) &&
        isfinite(l->action_limit) &&
        l->state_limit>0 &&
        l->action_limit>0;
}

static hecs_status check_state(
    const hecs_state *s,double limit)
{
    if(!s)
        return HECS_INVALID;

    if(!isfinite(s->x[0]) ||
       !isfinite(s->x[1]))
        return HECS_NONFINITE;

    if(fabs(s->x[0])>limit ||
       fabs(s->x[1])>limit)
        return HECS_ESCAPE;

    return HECS_OK;
}

static double dot(
    const double *a,const double *b,size_t n)
{
    double sum=0;
    size_t i;

    for(i=0;i<n;i++)
        sum+=a[i]*b[i];

    return sum;
}

/*
 * Internal evaluator.
 * Bank validated at the public boundary.
 */
static hecs_status predict_checked(
    const hecs_bank *bank,
    const hecs_state *state,
    double action,
    const hecs_limits *limits,
    hecs_state *out)
{
    double a,b,c,f[20];
    const double *w=bank->coefficients;
    hecs_state next;
    hecs_status rc;

    rc=check_state(state,limits->state_limit);

    if(rc!=HECS_OK)
        return rc;

    if(!isfinite(action))
        return HECS_NONFINITE;

    if(fabs(action)>limits->action_limit)
        return HECS_INVALID;

    a=state->x[0];
    b=state->x[1];
    c=action;

    f[0]=1;
    f[1]=a;
    f[2]=b;
    f[3]=c;

    if(bank->family==HECS_AFFINE){
        next.x[0]=dot(w,f,4);
        next.x[1]=dot(w+4,f,4);
    }else{
        f[4]=a*a;
        f[5]=a*b;
        f[6]=a*c;
        f[7]=b*b;
        f[8]=b*c;
        f[9]=c*c;

        if(bank->family==HECS_QUADRATIC){
            next.x[0]=dot(w,f,10);
            next.x[1]=dot(w+10,f,10);
        }else{
            f[10]=f[4]*a;
            f[11]=f[4]*b;
            f[12]=f[4]*c;
            f[13]=a*f[7];
            f[14]=f[5]*c;
            f[15]=a*f[9];
            f[16]=f[7]*b;
            f[17]=f[7]*c;
            f[18]=b*f[9];
            f[19]=f[9]*c;

            next.x[0]=dot(w,f,20);

            if(bank->family==HECS_CUBIC_SHARED)
                next.x[1]=next.x[0]+dot(w+20,f,10);
            else
                next.x[1]=dot(w+20,f,20);
        }
    }

    rc=check_state(&next,limits->state_limit);

    if(rc!=HECS_OK)
        return rc;

    *out=next;
    return HECS_OK;
}

hecs_status hecs_predict(
    const hecs_bank *bank,
    const hecs_state *state,
    double action,
    const hecs_limits *limits,
    hecs_state *out)
{
    hecs_status rc=hecs_validate(bank);

    if(rc!=HECS_OK)
        return rc;

    if(!out || !valid_limits(limits))
        return HECS_INVALID;

    return predict_checked(
        bank,state,action,limits,out
    );
}

hecs_status hecs_feedback(
    const hecs_state *state,
    const hecs_state *target,
    const double covector[2],
    double gain,
    double action_limit,
    double *out)
{
    double action;

    if(!state || !target || !covector || !out ||
       !isfinite(gain) || gain<=0 ||
       !isfinite(action_limit) || action_limit<=0)
        return HECS_INVALID;

    if(!isfinite(state->x[0]) ||
       !isfinite(state->x[1]) ||
       !isfinite(target->x[0]) ||
       !isfinite(target->x[1]) ||
       !isfinite(covector[0]) ||
       !isfinite(covector[1]))
        return HECS_NONFINITE;

    action=gain*(
        covector[0]*(target->x[0]-state->x[0])+
        covector[1]*(target->x[1]-state->x[1])
    );

    if(!isfinite(action))
        return HECS_NONFINITE;

    if(action>action_limit)
        action=action_limit;

    if(action< -action_limit)
        action= -action_limit;

    *out=action;
    return HECS_OK;
}

static int valid_objective(
    const hecs_objective *o)
{
    return o &&
        isfinite(o->target.x[0]) &&
        isfinite(o->target.x[1]) &&
        isfinite(o->state_weight[0]) &&
        isfinite(o->state_weight[1]) &&
        isfinite(o->action_weight) &&
        isfinite(o->terminal_weight) &&
        o->state_weight[0]>=0 &&
        o->state_weight[1]>=0 &&
        o->action_weight>=0 &&
        o->terminal_weight>=0;
}

static double state_cost(
    const hecs_state *s,
    const hecs_objective *o)
{
    double a=s->x[0]-o->target.x[0];
    double b=s->x[1]-o->target.x[1];

    return o->state_weight[0]*a*a+
           o->state_weight[1]*b*b;
}

hecs_status hecs_evaluate(
    const hecs_bank *bank,
    const hecs_state *initial,
    const hecs_objective *objective,
    const hecs_limits *limits,
    const hecs_plan *plan,
    hecs_result *out)
{
    hecs_result result;
    hecs_status rc;
    uint32_t i,j;
    size_t required;

    rc=hecs_validate(bank);

    if(rc!=HECS_OK)
        return rc;

    if(!out || !valid_limits(limits) ||
       !valid_objective(objective) ||
       !plan || !plan->actions)
        return HECS_INVALID;

    rc=check_state(initial,limits->state_limit);

    if(rc!=HECS_OK)
        return rc;

    if(!plan->horizon ||
       plan->horizon>HECS_MAX_HORIZON ||
       !plan->candidates ||
       plan->candidates>HECS_MAX_CANDIDATES)
        return HECS_INVALID;

    required=(size_t)plan->horizon*
        plan->candidates;

    if(plan->action_count!=required)
        return HECS_INVALID;

    /*
     * Reserve worst-case work before execution.
     * Never silently compare incomplete candidates.
     */
    if(required>limits->max_transitions)
        return HECS_BUDGET;

    memset(&result,0,sizeof(result));
    result.selected=UINT32_MAX;

    for(i=0;i<plan->candidates;i++){
        hecs_state state=*initial;
        double cost=0;
        int valid=1;

        for(j=0;j<plan->horizon;j++){
            double action=plan->actions[
                (size_t)i*plan->horizon+j
            ];

            hecs_state next;

            result.transitions++;

            rc=predict_checked(
                bank,&state,action,limits,&next
            );

            if(rc!=HECS_OK){
                valid=0;
                break;
            }

            state=next;

            cost+=state_cost(&state,objective)+
                objective->action_weight*
                action*action;

            if(!isfinite(cost)){
                valid=0;
                break;
            }
        }

        if(valid){
            cost+=objective->terminal_weight*
                state_cost(&state,objective);

            if(!isfinite(cost))
                valid=0;
        }

        if(!valid){
            result.refused++;
            continue;
        }

        result.evaluated++;

        if(result.selected==UINT32_MAX ||
           cost<result.cost){
            result.selected=i;
            result.cost=cost;
            result.terminal=state;
            result.action=plan->actions[
                (size_t)i*plan->horizon
            ];
        }
    }

    *out=result;

    if(result.selected==UINT32_MAX)
        return HECS_ABSTAIN;

    return HECS_OK;
}

#include "hecs_compact.h"

hecs_status hecs_evaluate_compact(
    const hecs_bank *bank,
    const hecs_state *initial,
    const hecs_objective *objective,
    const hecs_limits *limits,
    const hecs_compact_plan *plan,
    hecs_result *out)
{
    hecs_result result;
    hecs_status rc;
    uint32_t i,j;
    size_t required,blocks,k;

    rc=hecs_validate(bank);

    if(rc!=HECS_OK)
        return rc;

    if(!out || !valid_limits(limits) ||
       !valid_objective(objective) ||
       !plan || !plan->indices ||
       !plan->alphabet)
        return HECS_INVALID;

    rc=check_state(initial,limits->state_limit);

    if(rc!=HECS_OK)
        return rc;

    if(!plan->horizon ||
       plan->horizon>HECS_MAX_HORIZON ||
       !plan->candidates ||
       plan->candidates>HECS_MAX_CANDIDATES)
        return HECS_INVALID;

    required=(size_t)plan->horizon*
        plan->candidates;

    if(!plan->block_steps ||
       plan->block_steps>plan->horizon ||
       !plan->alphabet_count ||
       plan->alphabet_count>HECS_MAX_ALPHABET)
        return HECS_INVALID;

    blocks=1+(plan->horizon-1)/plan->block_steps;

    if(plan->index_count!=blocks*plan->candidates)
        return HECS_INVALID;

    /*
     * Reserve worst-case work before execution.
     * Never silently compare incomplete candidates.
     */
    if(required>limits->max_transitions)
        return HECS_BUDGET;

    /*
     * Validate index structure before accessing
     * the alphabet. Numerical action refusal
     * remains identical to the dense evaluator.
     */
    for(k=0;k<plan->index_count;k++)
        if(plan->indices[k]>=plan->alphabet_count)
            return HECS_INVALID;

    memset(&result,0,sizeof(result));
    result.selected=UINT32_MAX;

    for(i=0;i<plan->candidates;i++){
        hecs_state state=*initial;
        double cost=0;
        int valid=1;
        size_t cursor=(size_t)i*blocks;
        uint32_t remaining=0;
        double action=0;

        for(j=0;j<plan->horizon;j++){
            if(!remaining){
                action=plan->alphabet[
                    plan->indices[cursor++]
                ];

                remaining=plan->block_steps;
            }

            remaining--;

            hecs_state next;

            result.transitions++;

            rc=predict_checked(
                bank,&state,action,limits,&next
            );

            if(rc!=HECS_OK){
                valid=0;
                break;
            }

            state=next;

            cost+=state_cost(&state,objective)+
                objective->action_weight*
                action*action;

            if(!isfinite(cost)){
                valid=0;
                break;
            }
        }

        if(valid){
            cost+=objective->terminal_weight*
                state_cost(&state,objective);

            if(!isfinite(cost))
                valid=0;
        }

        if(!valid){
            result.refused++;
            continue;
        }

        result.evaluated++;

        if(result.selected==UINT32_MAX ||
           cost<result.cost){
            result.selected=i;
            result.cost=cost;
            result.terminal=state;
            result.action=plan->alphabet[
                plan->indices[(size_t)i*blocks]
            ];
        }
    }

    *out=result;

    if(result.selected==UINT32_MAX)
        return HECS_ABSTAIN;

    return HECS_OK;
}
