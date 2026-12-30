#ifndef ELPIS_FURYAN_LOCUS_H
#define ELPIS_FURYAN_LOCUS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FL_ABI_VERSION 1u
#define FL_RANKS 9u
#define FL_MAX_OPERATIONS 60u
#define FL_MAX_EDGES 480u
#define FL_MAX_TAILS 480u
#define FL_MAX_LOCI 480u

typedef enum {
    FL_OK = 0,
    FL_INVALID = 1,
    FL_CAPACITY = 2,
    FL_BAD_WITNESS = 3,
    FL_UNSAT = 4,
    FL_INDETERMINATE = 5
} fl_status;

typedef enum {
    FL_PRECEDES = 1,
    FL_ROUTE = 2,
    FL_MEMORY = 3
} fl_kind;

/*
 * Operations are dense caller-owned indices.
 * They are not Geodome addresses or physical ports.
 */

typedef struct {
    uint8_t kind;
    uint8_t source;
    uint8_t destination;
} fl_edge;

typedef struct {
    uint8_t kind;
    uint8_t lane;
    uint8_t after;
} fl_tail;

/*
 * Each edge and tail has an identity given by its array index.
 * Non-PRECEDES edge loci appear first, in edge order.
 * Tail loci follow, in tail order.
 */

typedef struct {
    uint32_t abi;
    uint32_t operation_count;
    uint32_t edge_count;
    uint32_t tail_count;

    fl_edge edges[FL_MAX_EDGES];
    fl_tail tails[FL_MAX_TAILS];
} fl_problem;

typedef struct {
    uint32_t abi;
    uint32_t operation_count;
    uint32_t locus_count;

    uint8_t ranks[FL_MAX_OPERATIONS];
    uint8_t loci[FL_MAX_LOCI];
} fl_certificate;

/*
 * Validate structural domain and capacity.
 * Does not establish satisfiability.
 */
fl_status fl_validate(const fl_problem *problem);

/*
 * Verify one complete witness against the supplied problem.
 * Does not search, reserve resources, or mutate either input.
 * FL_BAD_WITNESS does not imply FL_UNSAT.
 */
fl_status fl_verify(
    const fl_problem *problem,
    const fl_certificate *certificate
);


/*
 * Resolver accounting.
 *
 * One fuel unit is charged before each metered elementary
 * operation. Exhaustion never publishes a partial certificate.
 *
 * Statistics are published for valid resolver invocations,
 * including UNSAT and INDETERMINATE.
 */
typedef struct {
    uint64_t fuel_used;
    uint64_t rank_nodes;
    uint64_t propagation_passes;
    uint64_t matching_steps;
    uint64_t complete_assignments;
} fl_statistics;

/*
 * All resolver workspace is fixed-capacity and automatic.
 *
 * FL_OK: complete independently verified certificate.
 * FL_UNSAT: complete finite search proved infeasibility.
 * FL_INDETERMINATE: fuel exhausted before proof.
 *
 * Certificate output remains unchanged on every non-OK result.
 * Input and output objects must be distinct, nonoverlapping,
 * correctly aligned objects.
 */
fl_status fl_resolve(
    const fl_problem *problem,
    uint64_t fuel,
    fl_certificate *certificate,
    fl_statistics *statistics
);


/*
 * Borrow operation-indexed unavailable rank masks.
 * Only active operation lanes are examined.
 * Bits outside the nine-rank domain are invalid.
 * Inputs must remain immutable for the duration of the call.
 * No capacity is reserved by successful resolution.
 */
fl_status fl_resolve_masked(
    const fl_problem *problem,
    const uint16_t unavailable[FL_MAX_OPERATIONS],
    uint64_t fuel,
    fl_certificate *certificate,
    fl_statistics *statistics
);

#ifdef __cplusplus
}
#endif

#endif
