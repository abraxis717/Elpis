#include "bridge.h"
/* Deterministic native caller, independent of ngpt_infer and mode proposals.
 * This owner experiment pins M. I and G are geometric controls only. */
int ngpt_address_read(const ct_runtime *owner,const eve_coordinate *snapshot,
                      const eve_locator *expected,const eve_key *key,
                      const m0_request *word,m0_view *out){
    if(!word||word->abi!=M0_ABI||word->profile!=M0_M)return CT_INVALID;
    return m0_owner_read(owner,snapshot,expected,key,word,out);
}

#include "ngpt_objective.inc"

#include "ngpt_governor.inc"
