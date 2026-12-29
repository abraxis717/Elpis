
#include "bridge.h"
/* Private coordinator extension. Enter only under Core::cognitive_call. */
int m0_owner_read(const ct_runtime *r,const eve_coordinate *snapshot,
                  const eve_locator *expected,const eve_key *key,
                  const m0_request *q,m0_view *out){
    if(!r||!snapshot||!expected||!key||!q||!out||q->length>M0_CAP||
       q->profile!=M0_M||r->width!=3)return CT_INVALID;
    if(r->failed)return CT_POISONED;
    if(r->token||r->admission.busy)return CT_BUSY;
    int rc=current(r,snapshot);
    if(rc)return rc;
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_ARCS]=q->length}});
    if(rc)return rc;
    m0_view next={0};
    if(m0_resolve(r->index,q,&next.route))return CT_INVALID;
    if(next.route.vertex!=expected->vertex)return CT_STALE;
    /* Require one unambiguous live association in this experimental adapter. */
    eve_answer a;
    rc=ct_lookup(r,snapshot,key,&a);
    if(rc)return rc;
    if(a.records!=1||a.locators!=1||a.distinct_conflict)return CT_AUTHORITY;
    eve_member member;
    uint32_t n=0;
    rc=eve_page(r->evidence,snapshot,key,0,1,&member,&n);
    if(rc)return rc;
    cb_view view=ct_live_view(r);
    if(n!=1||member.locator.vertex!=next.route.vertex||
       cb_validate(&view,expected)||cb_validate(&view,&member.locator))
        return CT_STALE;
    double slow[CGR_PARAMS],fast[CGR_PARAMS];
    rc=ct_read(r,snapshot,next.route.code,next.row,3,slow,fast,&next.locator);
    if(rc)return rc;
    *out=next;
    return 0;
}

static int gm_owner_validate_evidence(const ct_runtime *r,const eve_coordinate *snapshot,
                  const eve_locator *expected,const eve_key *key,
                  const m0_request *q,m0_view *out){
    if(!r||!snapshot||!expected||!key||!q||!out||q->length>M0_CAP||
       q->profile!=M0_M||r->width!=3)return CT_INVALID;
    if(r->failed)return CT_POISONED;
    if(r->token||r->admission.busy)return CT_BUSY;
    int rc=current(r,snapshot);
    if(rc)return rc;
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_ARCS]=q->length}});
    if(rc)return rc;
    m0_view next={0};
    if(m0_resolve(r->index,q,&next.route))return CT_INVALID;
    if(next.route.vertex!=expected->vertex)return CT_STALE;
    /* Require one unambiguous live association in this experimental adapter. */
    eve_answer a;
    rc=ct_lookup(r,snapshot,key,&a);
    if(rc)return rc;
    if(a.records!=1||a.locators!=1||a.distinct_conflict)return CT_AUTHORITY;
    eve_member member;
    uint32_t n=0;
    rc=eve_page(r->evidence,snapshot,key,0,1,&member,&n);
    if(rc)return rc;
    cb_view view=ct_live_view(r);
    if(n!=1||member.locator.vertex!=next.route.vertex||
       cb_validate(&view,expected)||cb_validate(&view,&member.locator))
        return CT_STALE;

    (void)out;
    return 0;
}
