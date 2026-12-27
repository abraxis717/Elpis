#ifndef ELPIS_HECS_PUBLISH_H
#define ELPIS_HECS_PUBLISH_H

#include "hecs.h"

#define HECS_PUBLICATION_ABI 1u
#define HECS_PUBLICATION_MAX_COEFFICIENTS 40u

typedef enum {
    HECS_PUB_OK=0,
    HECS_PUB_INVALID=1,
    HECS_PUB_OWNER=2,
    HECS_PUB_SCHEMA=3,
    HECS_PUB_STALE=4,
    HECS_PUB_CAPACITY=5,
    HECS_PUB_NUMERICAL=6,
    HECS_PUB_EXHAUSTED=7,
    HECS_PUB_EMPTY=8
} hecs_pub_status;

typedef struct {
    double mean[2];
    double transform[4];
} hecs_normalization;

typedef struct {
    uint64_t owner;
    uint64_t schema;
    uint64_t incarnation;
    uint64_t revision;
} hecs_revision;

typedef struct {
    hecs_bank bank;
    hecs_normalization normalization;
    hecs_limits limits;
} hecs_publication;

typedef struct {
    hecs_revision identity;
    hecs_family family;
    size_t count;
    size_t capacity;
    double *storage;
    hecs_normalization normalization;
    hecs_limits limits;
} hecs_bank_slot;

/*
 * Trusted caller owns the slot and storage.
 *
 * All operations are serialized.
 * Slot storage must not overlap the slot.
 * Borrowed bank views expire at publication.
 * Incarnation must be unique for each lifecycle
 * of a given owner/schema pair.
 *
 * No direct mutation of published storage.
 */

hecs_pub_status hecs_slot_init(
    hecs_bank_slot *slot,
    double *storage,
    size_t capacity,
    uint64_t owner,
    uint64_t schema,
    uint64_t incarnation
);

hecs_pub_status hecs_slot_publish(
    hecs_bank_slot *slot,
    const hecs_revision *expected,
    const hecs_publication *candidate,
    hecs_revision *published
);

hecs_pub_status hecs_slot_view(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    hecs_publication *out
);

hecs_pub_status hecs_revision_check(
    const hecs_bank_slot *slot,
    const hecs_revision *expected
);

#endif
