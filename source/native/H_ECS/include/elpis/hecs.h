#ifndef ELPIS_HECS_H
#define ELPIS_HECS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define HECS_ABI_VERSION 1u
#define HECS_MAX_HORIZON 256u
#define HECS_MAX_CANDIDATES 128u

typedef enum {
    HECS_AFFINE=1,
    HECS_QUADRATIC=2,
    HECS_CUBIC_SHARED=3,
    HECS_CUBIC_INDEPENDENT=4
} hecs_family;

typedef enum {
    HECS_OK=0,
    HECS_INVALID=1,
    HECS_NONFINITE=2,
    HECS_ESCAPE=3,
    HECS_BUDGET=4,
    HECS_ABSTAIN=5
} hecs_status;

typedef struct {
    double x[2];
} hecs_state;

/*
 * Borrowed immutable coefficient bank.
 * Caller owns storage and lifetime.
 */
typedef struct {
    hecs_family family;
    const double *coefficients;
    size_t count;
} hecs_bank;

typedef struct {
    double state_limit;
    double action_limit;
    uint32_t max_transitions;
} hecs_limits;

typedef struct {
    hecs_state target;
    double state_weight[2];
    double action_weight;
    double terminal_weight;
} hecs_objective;

typedef struct {
    uint32_t horizon;
    uint32_t candidates;
    const double *actions;
    size_t action_count;
} hecs_plan;

typedef struct {
    uint32_t transitions;
    uint32_t evaluated;
    uint32_t refused;
    uint32_t selected;
    double action;
    double cost;
    hecs_state terminal;
} hecs_result;

uint32_t hecs_abi_version(void);

size_t hecs_coefficient_count(hecs_family family);

hecs_status hecs_validate(const hecs_bank *bank);

hecs_status hecs_predict(
    const hecs_bank *bank,
    const hecs_state *state,
    double action,
    const hecs_limits *limits,
    hecs_state *out
);

hecs_status hecs_feedback(
    const hecs_state *state,
    const hecs_state *target,
    const double covector[2],
    double gain,
    double action_limit,
    double *out
);

hecs_status hecs_evaluate(
    const hecs_bank *bank,
    const hecs_state *initial,
    const hecs_objective *objective,
    const hecs_limits *limits,
    const hecs_plan *plan,
    hecs_result *out
);

#ifdef __cplusplus
}
#endif

#endif
