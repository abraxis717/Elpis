#ifndef ELPIS_FURYAN_OWNER_H
#define ELPIS_FURYAN_OWNER_H

#include "elpis/furyan_revision.h"

/*
 * Full owner lineage is retained separately from the
 * compact Furyan revision coordinate.
 *
 * No truncation or digest substitution.
 */
typedef struct {
    uint8_t session[32];
    uint64_t instance;
    uint64_t generation;
    uint8_t state_root[32];
    uint64_t store_instance;
    uint64_t revision;
    uint64_t admission_revision;
} fl_owner_lineage;

typedef struct {
    fl_owner_lineage lineage;
    fl_revision_certificate witness;
} fl_owner_certificate;

#endif
