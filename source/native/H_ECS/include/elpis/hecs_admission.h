#ifndef ELPIS_HECS_ADMISSION_H
#define ELPIS_HECS_ADMISSION_H

#include <stdint.h>

#define HECS_ADM_DELAY 6u
#define HECS_ADM_REFRESH 8u
#define HECS_ADM_PERIOD 256u
#define HECS_ADM_WINDOW 64u
#define HECS_ADM_COOLDOWN 64u
#define HECS_ADM_WARMUP 32u

typedef enum {
    HECS_ADM_OK=0,
    HECS_ADM_INVALID=1,
    HECS_ADM_STALE=2,
    HECS_ADM_SEQUENCE=3,
    HECS_ADM_NUMERICAL=4
} hecs_adm_status;

typedef struct {
    double baseline;
    double candidate;
    uint64_t target;
    unsigned valid;
    unsigned eligible;
} hecs_adm_pending;

typedef struct {
    double loss[2];
    uint64_t matured;
    unsigned active;
} hecs_adm_gate;

typedef struct {
    double fast;
    double slow;
    uint64_t matured;
    uint64_t probe_until;
    uint64_t next_event;
    uint64_t events;
    unsigned streak;
} hecs_adm_wake;

typedef struct {
    hecs_adm_pending pending[HECS_ADM_DELAY];
    hecs_adm_gate gate;
    hecs_adm_wake wake;

    uint64_t revision;
    uint64_t origin;
    uint64_t tick;

    unsigned initialized;
    unsigned opened;
    unsigned enabled;
    unsigned run_age;
    unsigned refresh_valid;
    unsigned refresh_requested;
} hecs_admission;

typedef struct {
    uint64_t revision;
    uint64_t tick;
    unsigned enabled;
    unsigned refresh;
    unsigned active;
    unsigned event;
} hecs_adm_request;

typedef struct {
    uint64_t revision;
    uint64_t tick;
    double prediction;
    unsigned selected;
    unsigned eligible;
} hecs_adm_result;

/*
 * Caller-owned storage; serialized calls.
 *
 * One successful begin must be followed by one
 * successful finish before the next observation.
 *
 * Observations must be consecutive within a revision.
 * A higher revision resets the entire admission state.
 *
 * Predictions refer to tick + HECS_ADM_DELAY.
 * The caller owns prediction generation and admission.
 *
 * candidate_valid describes the current candidate.
 * refresh_ok describes successful refresh completion
 * and must be zero when refresh was not requested.
 *
 * Failed calls preserve state and output.
 * Input, state and output storage must not overlap.
 */

void hecs_admission_init(hecs_admission *state);

hecs_adm_status hecs_admission_begin(
    hecs_admission *state,
    uint64_t revision,
    uint64_t tick,
    double observed,
    hecs_adm_request *request);

hecs_adm_status hecs_admission_finish(
    hecs_admission *state,
    uint64_t revision,
    uint64_t tick,
    double baseline,
    double candidate,
    unsigned candidate_valid,
    unsigned refresh_ok,
    hecs_adm_result *result);

#endif
