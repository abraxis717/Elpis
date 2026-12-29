#ifndef ELPIS_NGPT_GOVERNOR_H
#define ELPIS_NGPT_GOVERNOR_H

#include "bridge.h"
#include "ngpt_objective.h"
#include "../../GPTMonodromy/include/gm_anchor.h"

typedef struct {
    uint32_t code,vertex,arc,reserved;
    eve_locator locator;
} gm_resident_candidate;
typedef struct {
    uint32_t count;
    uint32_t examined;
    gm_resident_candidate candidates[6];
} gm_neighbor_view;

/* Owner-backed geometry and residency operations. */
int gm_resident_locator(
    const ct_runtime *,const eve_coordinate *,
    uint32_t,eve_locator *);

int gm_resident_neighbors(
    const ct_runtime *,const eve_coordinate *,
    uint32_t,gm_neighbor_view *);

int gm_owner_resolve_word(
    const ct_runtime *,const eve_coordinate *,
    const m0_request *,m0_route *);

int gm_owner_anchor_word(
    const ct_runtime *,const eve_coordinate *,
    uint32_t,uint32_t,uint32_t,uint32_t,
    gm_anchor_route *);

int gm_governor_validate_snapshot(
    const ct_runtime *,const eve_coordinate *);

/*
 * Advisory proposal only.
 * A selected geometric word is not an
 * admitted transaction or committed effect.
 */
typedef struct {
    ngo_selection selection;
    m0_route route;
    uint32_t origin_code;
    uint32_t initial_sheet;
    uint32_t length;
    uint32_t committed;
    uint32_t arcs[NGO_MAX_WORD];
    double row[3];
    eve_locator locator;
} ngpt_governor_proposal;

int ngpt_governor_construct(
    const ct_runtime *,
    const eve_coordinate *,
    const ngo_objective *,
    const eve_key *,
    ngpt_governor_proposal *);

#include "../../GPTMonodromy/include/gm_search.h"

int gm_owner_search(
    const ct_runtime *,
    const eve_coordinate *,
    const gms_request *,
    gms_workspace *,
    gms_result *
);

int ngpt_governor_construct_lifted(
    const ct_runtime *,
    const eve_coordinate *,
    const ngo_objective *,
    const eve_key *,
    uint32_t,
    uint32_t,
    gms_workspace *,
    gms_result *,
    ngpt_governor_proposal *
);

#include "../../GPTMonodromy/include/gm_intervention.h"

/*
 * Advisory numerical prediction.
 * The proposal is revalidated against live owner state.
 * No numerical mutation or execution permit.
 */
int ngpt_governor_intervention(
    const ct_runtime *,
    const eve_coordinate *,
    const eve_key *,
    const ngpt_governor_proposal *,
    gmi_prediction *
);


enum {
    NGI_ABSTAIN=0,
    NGI_SELECTED=1
};

typedef struct {
    uint32_t outcome;
    uint32_t selected_op;
    uint32_t evaluated;
    uint32_t eligible_mask;
    double baseline_energy;
    double selected_energy;
    double energies[6];
    gmi_prediction prediction;
} ngpt_intervention_selection;

int ngpt_governor_select_intervention(
    const ct_runtime *,
    const eve_coordinate *,
    const eve_key *,
    const ngpt_governor_proposal *,
    uint32_t,
    double,
    ngpt_intervention_selection *
);

#endif
