/* Trusted DEV entry only. Shares the existing once-per-turn structural slot. */
extern int pc_goal_execute(const uint8_t q[140],uint8_t out[9260]);
int pc_goal_owner_call(ct_runtime *r,const uint8_t q[140],uint8_t out[9260]){
    if(!r||!q||!out)return CT_INVALID;
    if(r->token||pc_struct_busy(r->pc_structural)||r->pc_structural_started)return CT_BUSY;
    if(!r->ledger.open)return CT_FUEL;
    int rc=tb_charge(r,(ct_turn_budget){0});if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});if(rc)return rc;
    r->pc_structural_started=1; /* charge and consume allowance even on malformed query */
    return pc_goal_execute(q,out)?CT_INVALID:0;
}
