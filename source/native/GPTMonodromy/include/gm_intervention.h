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

#endif
