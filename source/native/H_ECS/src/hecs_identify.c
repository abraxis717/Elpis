#include "hecs_identify.h"
#include <math.h>

static int positive(double x)
{
    return isfinite(x) && x>0;
}

hecs_id_status hecs_identify_affine(
    const hecs_bank *bank,
    const hecs_id_limits *limits,
    hecs_identification *out)
{
    const double *w;
    double a,b,c,d,b0,b1;
    double tr,disc,gap,l0,l1,lambda,other;
    double u0,u1,v0,v1,n0,n1,n;
    double gain,bnorm,amp,r0,r1,scale;
    hecs_identification r;

    if(!out || !limits ||
       hecs_validate(bank)!=HECS_OK ||
       bank->family!=HECS_AFFINE)
        return HECS_ID_INVALID;

    if(!positive(limits->min_eigen_gap) ||
       !positive(limits->min_action_gain) ||
       !positive(limits->max_amplification) ||
       !positive(limits->max_residual) ||
       !positive(limits->max_persistence_error) ||
       !positive(limits->max_spectral_radius))
        return HECS_ID_INVALID;

    w=bank->coefficients;

    a=w[1];
    b=w[2];
    c=w[5];
    d=w[6];

    b0=w[3];
    b1=w[7];

    tr=a+d;

    disc=(a-d)*(a-d)+4*b*c;

    if(!isfinite(tr) || !isfinite(disc))
        return HECS_ID_INVALID;

    if(disc<0)
        return HECS_ID_COMPLEX;

    gap=sqrt(disc);

    if(gap<limits->min_eigen_gap)
        return HECS_ID_DEGENERATE;

    l0=0.5*(tr+gap);
    l1=0.5*(tr-gap);

    if(!isfinite(l0) || !isfinite(l1))
        return HECS_ID_INVALID;

    if(fmax(fabs(l0),fabs(l1))>
       limits->max_spectral_radius)
        return HECS_ID_UNSTABLE;

    if(fabs(l0-1)<=fabs(l1-1)){
        lambda=l0;
        other=l1;
    }else{
        lambda=l1;
        other=l0;
    }

    if(fabs(lambda-1)>
       limits->max_persistence_error)
        return HECS_ID_NONPERSISTENT;

    /*
     * Two algebraically equivalent candidates
     * for the left eigenvector.
     */
    u0=c;
    u1=lambda-a;

    v0=lambda-d;
    v1=b;

    n0=hypot(u0,u1);
    n1=hypot(v0,v1);

    if(n1>n0){
        u0=v0;
        u1=v1;
        n=n1;
    }else{
        n=n0;
    }

    if(!positive(n))
        return HECS_ID_DEGENERATE;

    u0/=n;
    u1/=n;

    gain=u0*b0+u1*b1;

    if(!isfinite(gain) ||
       fabs(gain)<limits->min_action_gain)
        return HECS_ID_UNCONTROLLABLE;

    bnorm=hypot(b0,b1);
    amp=bnorm/fabs(gain);

    if(!isfinite(amp) ||
       amp>limits->max_amplification)
        return HECS_ID_AMPLIFICATION;

    r0=u0*a+u1*c-lambda*u0;
    r1=u0*b+u1*d-lambda*u1;

    scale=1+fabs(a)+fabs(b)+
        fabs(c)+fabs(d)+fabs(lambda);

    r.residual=hypot(r0,r1)/scale;

    if(!isfinite(r.residual) ||
       r.residual>limits->max_residual)
        return HECS_ID_RESIDUAL;

    r.covector[0]=u0/gain;
    r.covector[1]=u1/gain;

    r.eigenvalue=lambda;
    r.other_eigenvalue=other;
    r.eigen_gap=gap;
    r.action_gain=fabs(gain);
    r.amplification=amp;

    r.bias=r.covector[0]*w[0]+
           r.covector[1]*w[4];

    if(!isfinite(r.covector[0]) ||
       !isfinite(r.covector[1]) ||
       !isfinite(r.bias))
        return HECS_ID_INVALID;

    if(fabs(
        r.covector[0]*b0+
        r.covector[1]*b1-1
    )>1e-9)
        return HECS_ID_RESIDUAL;

    *out=r;

    return HECS_ID_OK;
}
