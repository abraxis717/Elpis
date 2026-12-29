#ifndef NGPT_OBJECTIVE_H
#define NGPT_OBJECTIVE_H

#include <stdint.h>

enum {
    NGO_ABI = 1,
    NGO_MAX_CANDIDATES = 6,
    NGO_MAX_WORD = 512
};

#define NGO_ANY UINT32_MAX

enum ngo_objective_kind {
    NGO_OBSERVE_RESIDENT = 1,
    NGO_SELECT_ADJACENT = 2,
    NGO_APPROACH_ANCHOR = 3,
    NGO_MATCH_TRANSPORT = 4,
    NGO_ABSTAIN = 5
};

enum ngo_outcome {
    NGO_SELECTED = 1,
    NGO_NO_ELIGIBLE = 2,
    NGO_EXPLICIT_ABSTENTION = 3
};

enum ngo_status {
    NGO_OK = 0,
    NGO_INVALID = 1
};

enum ngo_flags {
    NGO_RESIDENT = 1u,
    NGO_COMMITTED = 2u,
    NGO_PROGRESS = 4u,
    NGO_ADJACENT = 8u
};

/*
 * Constraints, not execution authority.
 * required_op is an S3 operation or NGO_ANY.
 * axis/polarity identify a geometric target.
 */
typedef struct {
    uint32_t abi;
    uint32_t kind;
    uint32_t origin_code;
    uint32_t target_code;
    uint32_t initial_sheet;
    uint32_t required_op;
    uint32_t max_arcs;
    uint32_t axis;
    uint32_t polarity;
} ngo_objective;

/*
 * Bounded candidate facts supplied by the
 * observation/construction layer.
 *
 * No locator or admission authority is
 * manufactured by this selector.
 */
typedef struct {
    uint32_t code;
    uint32_t vertex;
    uint32_t first_arc;
    uint32_t length;
    uint32_t op;
    uint32_t flags;
    int32_t progress;
    uint32_t reserved;
} ngo_candidate;

typedef struct {
    uint32_t outcome;
    uint32_t selected_index;
    uint32_t examined;
    uint32_t eligible;
    ngo_candidate candidate;
} ngo_selection;

int ngo_validate(const ngo_objective *objective);

int ngo_select(
    const ngo_objective *objective,
    const ngo_candidate *candidates,
    uint32_t count,
    ngo_selection *out
);

#endif
