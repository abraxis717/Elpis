#ifndef ELPIS_HECS_IDENTIFY_H
#define ELPIS_HECS_IDENTIFY_H

#include "hecs.h"

typedef enum {
    HECS_ID_OK=0,
    HECS_ID_INVALID=1,
    HECS_ID_COMPLEX=2,
    HECS_ID_DEGENERATE=3,
    HECS_ID_UNCONTROLLABLE=4,
    HECS_ID_AMPLIFICATION=5,
    HECS_ID_RESIDUAL=6,
    HECS_ID_NONPERSISTENT=7,
    HECS_ID_UNSTABLE=8
} hecs_id_status;

typedef struct {
    double min_eigen_gap;
    double min_action_gain;
    double max_amplification;
    double max_residual;
    double max_persistence_error;
    double max_spectral_radius;
} hecs_id_limits;

typedef struct {
    double covector[2];
    double eigenvalue;
    double other_eigenvalue;
    double eigen_gap;
    double action_gain;
    double amplification;
    double residual;
    double bias;
} hecs_identification;

hecs_id_status hecs_identify_affine(
    const hecs_bank *bank,
    const hecs_id_limits *limits,
    hecs_identification *out
);

#endif
