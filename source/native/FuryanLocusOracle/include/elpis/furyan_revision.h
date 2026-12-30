#ifndef ELPIS_FURYAN_REVISION_H
#define ELPIS_FURYAN_REVISION_H

#include "elpis/furyan_symmetry.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FL_REVISION_ABI 1u
#define FL_PHYSICAL_RANKS 9u
#define FL_PHYSICAL_RANK_MASK UINT16_C(511)

/*
 * Advisory projection of caller-owned committed authority.
 *
 * The adapter must supply a unique owner incarnation,
 * a committed revision, a resource revision and a
 * geometry generation.
 *
 * These fields do not independently authenticate an owner.
 */

typedef struct {
    uint64_t owner_instance;
    uint64_t committed_revision;
    uint64_t resource_revision;
    uint64_t geometry_generation;
} fl_revision_coordinate;

/*
 * Each of the sixty ports has nine logical rank slots.
 *
 * A set bit denotes unavailable capacity.
 * This is a borrowed snapshot, not an allocator.
 */

typedef struct {
    fl_revision_coordinate coordinate;
    uint16_t unavailable[GM_PORT_COUNT];
} fl_resource_snapshot;

typedef enum {
    FL_ADMISSION_VALID = 0,
    FL_ADMISSION_INVALID = 1,
    FL_ADMISSION_STALE = 2,
    FL_ADMISSION_CONFLICT = 3,
    FL_ADMISSION_BAD_WITNESS = 4
} fl_admission_status;

/*
 * Complete bounded proposal envelope.
 *
 * Retains exact problem, binding, certificate and
 * resource snapshot. No external mutable pointers.
 *
 * This is an in-process C representation, not a wire ABI.
 */

typedef struct {
    uint32_t abi;
    fl_problem problem;
    fl_port_binding binding;
    fl_certificate certificate;
    fl_resource_snapshot snapshot;
} fl_revision_certificate;

fl_admission_status fl_snapshot_validate(
    const fl_resource_snapshot *snapshot
);

fl_admission_status fl_revision_prepare(
    const gd_index *geometry,
    const fl_problem *problem,
    const fl_port_binding *binding,
    const fl_certificate *certificate,
    const fl_resource_snapshot *snapshot,
    fl_revision_certificate *out
);

fl_admission_status fl_revision_validate(
    const gd_index *geometry,
    const fl_revision_certificate *proposal,
    const fl_resource_snapshot *current
);

/*
 * Pure resource projection under A5.
 *
 * Preserves revision labels for mathematical comparison.
 * The rotated result is not a new committed owner snapshot.
 */

fl_admission_status fl_rotate_snapshot(
    const gm_a5_action *action,
    const fl_resource_snapshot *snapshot,
    uint32_t element,
    fl_resource_snapshot *out
);


/*
 * Resolve and prepare a revision-bound proposal.
 * Fuel covers masked search, not fixed-capacity geometry
 * validation or envelope construction.
 * Output is unchanged on every non-FL_OK result.
 * Successful resolution does not reserve resources.
 */
fl_status fl_revision_resolve(
    const gd_index *geometry,
    const fl_problem *problem,
    const fl_port_binding *binding,
    const fl_resource_snapshot *snapshot,
    uint64_t fuel,
    fl_revision_certificate *out,
    fl_statistics *statistics
);

#ifdef __cplusplus
}
#endif

#endif
