#include "hecs_control.h"
#include <math.h>

hecs_status hecs_feedback_compensated(
    const hecs_identification *id,
    const hecs_state *state,
    const hecs_state *target,
    double rho,
    double action_limit,
    double *out)
{
    double q,goal,u;

    if(!id || !state || !target || !out ||
       !isfinite(rho) || rho<0 || rho>=1 ||
       !isfinite(action_limit) ||
       action_limit<=0)
        return HECS_INVALID;

    if(!isfinite(id->covector[0]) ||
       !isfinite(id->covector[1]) ||
       !isfinite(id->eigenvalue) ||
       !isfinite(id->bias) ||
       !isfinite(state->x[0]) ||
       !isfinite(state->x[1]) ||
       !isfinite(target->x[0]) ||
       !isfinite(target->x[1]))
        return HECS_NONFINITE;

    q=id->covector[0]*state->x[0]+
      id->covector[1]*state->x[1];

    goal=id->covector[0]*target->x[0]+
         id->covector[1]*target->x[1];

    u=(1-rho)*(goal-q)+
      (1-id->eigenvalue)*q-id->bias;

    if(!isfinite(u))
        return HECS_NONFINITE;

    if(u>action_limit)
        u=action_limit;

    if(u< -action_limit)
        u= -action_limit;

    *out=u;

    return HECS_OK;
}
