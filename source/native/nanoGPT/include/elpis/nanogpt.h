#ifndef ELPIS_NATIVE_NANOGPT_H
#define ELPIS_NATIVE_NANOGPT_H

/* Minimal causal GPT execution substrate for native operational events.
 * C99, scalar FP32, zero heap, bounded caller-owned weights and scratch.
 * Training is offline and separate. No built-in trained policy exists.
 */
#include <stdint.h>
#include "hecs_funnel.h"

#ifdef __cplusplus
extern "C" {
#endif

#define NGPT_ABI 1u
#define NGPT_WIDTH 16u
#define NGPT_HEADS 2u
#define NGPT_HEAD_WIDTH (NGPT_WIDTH/NGPT_HEADS)
#define NGPT_MLP 32u
#define NGPT_LAYERS 2u
#define NGPT_CONTEXT 16u
#define NGPT_VOCAB 64u
#define NGPT_MODES HECS_FUNNEL_MODE_COUNT

typedef enum {
    NGPT_OK=0, NGPT_INVALID=1, NGPT_NONFINITE=2,
    NGPT_UNQUALIFIED=3, NGPT_ABSTAIN=4
} ngpt_status;

typedef struct {
    float g1[NGPT_WIDTH],b1[NGPT_WIDTH];
    float wq[NGPT_WIDTH][NGPT_WIDTH];
    float wk[NGPT_WIDTH][NGPT_WIDTH];
    float wv[NGPT_WIDTH][NGPT_WIDTH];
    float wo[NGPT_WIDTH][NGPT_WIDTH];
    float g2[NGPT_WIDTH],b2[NGPT_WIDTH];
    float fc1[NGPT_MLP][NGPT_WIDTH],fc1b[NGPT_MLP];
    float fc2[NGPT_WIDTH][NGPT_MLP],fc2b[NGPT_WIDTH];
} ngpt_layer;

typedef struct {
    float tok[NGPT_VOCAB][NGPT_WIDTH];
    float pos[NGPT_CONTEXT][NGPT_WIDTH];
    ngpt_layer layer[NGPT_LAYERS];
    float final_g[NGPT_WIDTH],final_b[NGPT_WIDTH];
    float mode_head[NGPT_MODES][NGPT_WIDTH];
    float mode_bias[NGPT_MODES];
} ngpt_weights;

typedef struct {
    float h[NGPT_CONTEXT][NGPT_WIDTH];
    float q[NGPT_CONTEXT][NGPT_WIDTH];
    float k[NGPT_CONTEXT][NGPT_WIDTH];
    float v[NGPT_CONTEXT][NGPT_WIDTH];
    float norm[NGPT_WIDTH];
    float attn[NGPT_WIDTH];
    float ff[NGPT_MLP];
    float score[NGPT_CONTEXT];
} ngpt_scratch;

typedef struct {
    float logits[NGPT_MODES];
    unsigned mode;
    float margin;
} ngpt_decision;

/* The caller must attest offline validation before controlled use.
 * This bit is a runtime gate, not evidence that weights were trained.
 */
typedef struct {
    const ngpt_weights *weights;
    unsigned qualified;
    float min_margin;
} ngpt_governor;

/* Pure inference. The final event is the query position. */
ngpt_status ngpt_infer(const ngpt_weights *weights,
                       const uint8_t *events, unsigned count,
                       ngpt_scratch *scratch, ngpt_decision *out);

/* No mutation of harness state. Returns typed MODE_REQUEST only.
 * Caller MUST subsequently call hecs_funnel_admit().
 */
ngpt_status ngpt_governor_propose(
    const ngpt_governor *governor,
    const uint8_t *events, unsigned count,
    const hecs_funnel_envelope *observed,
    ngpt_scratch *scratch,
    hecs_funnel_request *out);

#ifdef __cplusplus
}
#endif
#endif
