#ifndef ELPIS_NANOGPT_NATIVE_H
#define ELPIS_NANOGPT_NATIVE_H

#include <stdint.h>
#include "nanogpt.h"
#include "elpis/cognitive_transaction.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NGPT_NATIVE_ABI 1u
#define NGPT_NATIVE_TOKENS 16u

typedef struct {
    ct_governor_observation observed;
    float margin;
    uint32_t mode;
    uint32_t abi;
    uint32_t reserved;
} ngpt_native_proposal;

/*
 * Encode a bounded operational observation.
 * No authoritative coordinate is reduced or hashed.
 */
int ngpt_native_encode(
    const ct_governor_observation *observed,
    uint8_t out[NGPT_NATIVE_TOKENS]);

/*
 * Advisory inference only.
 *
 * The caller owns weights and scratch.
 * No output is published on abstention or failure.
 */
int ngpt_native_propose(
    const ngpt_governor *governor,
    const ct_governor_observation *observed,
    ngpt_scratch *scratch,
    ngpt_native_proposal *out);

#ifdef __cplusplus
}
#endif

#endif
