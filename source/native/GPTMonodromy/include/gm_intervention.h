#include <math.h>
#ifndef ELPIS_GM_INTERVENTION_H
#define ELPIS_GM_INTERVENTION_H

#include <stdint.h>

enum {
    GMI_OK=0,
    GMI_INVALID=1,
    GMI_NONFINITE=2,
    GMI_NUMERICAL=3
};

typedef struct {
    double prediction[3];
    double residual[3];
    double energy;
} gmi_prediction;

/*
 * Read-only prediction.
 * The weight bank remains in its committed frame.
 * The result is not an admitted intervention.
 */
int gmi_evaluate(
    const double *weights,
    const double row[3],
    uint32_t op,
    gmi_prediction *out
);


/* Residual at the candidate's prospective committed row. */
int gmi_prospective_energy(
    const double *,
    const gmi_prediction *,
    double *
);


/*
 * Local refinement domain: finite, non-expanding
 * relative to the committed row's infinity norm.
 */
static inline int gmi_row_nonexpanding(
    const double current[3],
    const double proposed[3]
){
    if(!current||!proposed)return 0;

    double before=0.0;
    double after=0.0;

    for(unsigned i=0;i<3u;++i){
        if(!isfinite(current[i])||
           !isfinite(proposed[i]))
            return 0;

        const double a=fabs(current[i]);
        const double b=fabs(proposed[i]);

        if(a>before)before=a;
        if(b>after)after=b;
    }

    return after<=before;
}

#endif
