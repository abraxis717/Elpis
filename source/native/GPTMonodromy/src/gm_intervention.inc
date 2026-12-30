#include "../include/gm_intervention.h"
#include "elpis/cgc_r97w.h"
#include "m0.h"
#include <math.h>

static int gmi_private_transport(
    uint32_t op,
    const double in[3],
    double out[3])
{
    for(unsigned i=0;i<3;++i){
        unsigned j;

        if(m0_apply(op,i,&j)!=0||j>=3)
            return GMI_INVALID;

        out[j]=in[i];
    }

    return GMI_OK;
}

int gmi_evaluate(
    const double *weights,
    const double row[3],
    uint32_t op,
    gmi_prediction *out)
{
    if(!weights||!row||!out||op>=6)
        return GMI_INVALID;

    for(unsigned i=0;i<3;++i)
        if(!isfinite(row[i]))
            return GMI_NONFINITE;

    unsigned inverse;

    if(m0_inverse(op,&inverse)!=0)
        return GMI_INVALID;

    double x[5]={0.0,0.0,0.0,0.0,1.0};
    double y[3];

    int rc=gmi_private_transport(op,row,x);

    if(rc)return rc;

    cgr_status status=cgr_predict(
        weights,x,1,y
    );

    if(status==CGR_NONFINITE)
        return GMI_NONFINITE;

    if(status!=CGR_OK)
        return GMI_NUMERICAL;

    gmi_prediction next={0};

    rc=gmi_private_transport(inverse,y,next.prediction);

    if(rc)return rc;

    for(unsigned i=0;i<3;++i){
        next.residual[i]=
            next.prediction[i]-row[i];

        if(!isfinite(next.residual[i]))
            return GMI_NONFINITE;

        next.energy+=
            0.5*next.residual[i]*next.residual[i];
    }

    if(!isfinite(next.energy))
        return GMI_NONFINITE;

    *out=next;
    return GMI_OK;
}


/*
 * Evaluate the residual at a prospective committed row.
 * This is advisory, read-only and allocation-free.
 */
int gmi_prospective_energy(
    const double *weights,
    const gmi_prediction *candidate,
    double *out)
{
    if(!weights||!candidate||!out)
        return GMI_INVALID;

    gmi_prediction next;

    int rc=gmi_evaluate(
        weights,candidate->prediction,0u,&next
    );

    if(rc!=GMI_OK)return rc;

    *out=next.energy;
    return GMI_OK;
}
