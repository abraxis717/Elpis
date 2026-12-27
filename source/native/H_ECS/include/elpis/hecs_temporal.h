#ifndef ELPIS_HECS_TEMPORAL_H
#define ELPIS_HECS_TEMPORAL_H

#include <stddef.h>
#include <stdint.h>

#define HECS_TEMP_HISTORY 512u
#define HECS_TEMP_HORIZON 16u
#define HECS_TEMP_CATCHUP 32u
#define HECS_TEMP_REBASE 1024u

typedef enum {
    HECS_TEMP_OK=0,
    HECS_TEMP_INVALID=1,
    HECS_TEMP_STALE=2,
    HECS_TEMP_NUMERICAL=3
} hecs_temp_status;

typedef enum {
    HECS_TEMP_REUSE=0,
    HECS_TEMP_SLIDE=1,
    HECS_TEMP_REBUILD=2,
    HECS_TEMP_PERIODIC=3,
    HECS_TEMP_REVISION=4
} hecs_temp_operation;

typedef struct {
    double sum,sum2;
    double a,b,y;
    double aa,ab,bb,ay,by;
    unsigned updates;
} hecs_temp_stats;

typedef struct {
    hecs_temp_stats stats;
    uint64_t revision;
    uint64_t last;
    uint64_t origin;
    unsigned valid;
} hecs_temporal;

typedef struct {
    const float *samples;
    size_t count;
    uint64_t first_tick;
    uint64_t revision;
} hecs_temp_history;

typedef struct {
    double values[HECS_TEMP_HORIZON];
    uint64_t revision;
    uint64_t tick;
    unsigned operation;
    unsigned slides;
} hecs_temp_result;

/*
 * All storage is caller-owned.
 *
 * A revision identifies an immutable observation lineage.
 * Corrections to published history require a new revision.
 *
 * first_tick identifies samples[0].
 * tick identifies the newest observation of the requested
 * 512-sample window.
 *
 * Calls must be serialized. State and output must not
 * overlap each other or the input sample storage.
 *
 * Revision numbers must increase on lineage changes.
 * Failed requests leave estimator and output unchanged.
 */

void hecs_temporal_init(hecs_temporal *state);

hecs_temp_status hecs_temporal_forecast(
    hecs_temporal *state,
    const hecs_temp_history *history,
    uint64_t tick,
    hecs_temp_result *result);

#endif
