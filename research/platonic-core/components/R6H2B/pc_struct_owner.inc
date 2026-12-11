/* Appended to the existing coordinator owning TU. Trusted serialized owner. */
static int pc_struct_current(ct_runtime *r){
    if(!r||!pc_struct_live(r->pc_structural))return CT_INVALID;
    elpis_ecs_c_session_coordinate c;int rc=elpis_ecs_c_session_read_coordinate(r->session,&c);if(rc)return rc;
    const elpis_ecs_c_session_coordinate *p=&r->pc_structural_pin;
    return c.instance==p->instance&&c.generation==p->generation&&!memcmp(c.session,p->session,32)&&!memcmp(c.state_root,p->state_root,32)?0:CT_STALE;
}
static int pc_struct_idle(ct_runtime *r){if(!r)return CT_INVALID;return (r->token||r->ledger.open||pc_struct_busy(r->pc_structural))?CT_BUSY:0;}
int pc_struct_owner_rotate(ct_runtime *r){
    int rc=pc_struct_idle(r);if(rc)return rc;
    elpis_ecs_c_session_coordinate c;rc=elpis_ecs_c_session_read_coordinate(r->session,&c);if(rc)return rc;
    static const char domain[]="elpis.platonic.session.scope.v1";uint8_t le[16],scope[32];
    for(unsigned i=0;i<8;i++){le[i]=(uint8_t)(c.instance>>(8*i));le[8+i]=(uint8_t)(c.generation>>(8*i));}
    elpis_sha256_ctx h;elpis_sha256_init(&h);elpis_sha256_update(&h,domain,sizeof domain-1);elpis_sha256_update(&h,c.session,32);elpis_sha256_update(&h,le,16);elpis_sha256_update(&h,c.state_root,32);elpis_sha256_final(&h,scope);
    rc=pc_struct_rotate(r->pc_structural,scope);if(!rc){r->pc_structural_pin=c;r->pc_goal_pub_generation=0;r->pc_goal_pub_ticket=0;memset(r->pc_goal_pub_committed,0,9580);memset(r->pc_goal_pub_pending,0,9580);memset(r->pc_goal_pub_history,0,sizeof r->pc_goal_pub_history);memset(r->pc_goal_pub_history_pad,0,sizeof r->pc_goal_pub_history_pad);}return rc;
}
int pc_struct_owner_retire(ct_runtime *r){int rc=pc_struct_idle(r);if(rc)return rc;rc=pc_struct_retire(r->pc_structural);if(!rc){r->pc_goal_pub_generation=0;r->pc_goal_pub_ticket=0;memset(r->pc_goal_pub_committed,0,9580);memset(r->pc_goal_pub_pending,0,9580);memset(r->pc_goal_pub_history,0,sizeof r->pc_goal_pub_history);memset(r->pc_goal_pub_history_pad,0,sizeof r->pc_goal_pub_history_pad);}return rc;}
int pc_struct_owner_start(ct_runtime *r,const uint64_t b[4]){
    if(!r||!b)return CT_INVALID;
    if(r->token||pc_struct_busy(r->pc_structural))return CT_BUSY;
    if(!r->ledger.open)return CT_FUEL;
    int rc=tb_charge(r,(ct_turn_budget){0});if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    /* Exactly one structural allowance per native turn, even after stop. */
    if(r->pc_structural_started)return CT_BUSY;
    rc=pc_struct_start(r->pc_structural,b);if(!rc)r->pc_structural_started=1;return rc;
}
int pc_struct_owner_stop(ct_runtime *r){if(!r)return CT_INVALID;return pc_struct_stop(r->pc_structural);}
int pc_struct_owner_call(ct_runtime *r,const uint8_t *q,size_t n,uint8_t out[200]){
    if(!r)return CT_INVALID;
    if(r->token)return CT_BUSY;
    if(!r->ledger.open)return CT_FUEL;
    int rc=tb_charge(r,(ct_turn_budget){0});if(rc)return rc;
    rc=pc_struct_current(r);return rc?rc:pc_struct_dispatch(r->pc_structural,q,n,out);
}
int pc_struct_owner_usage(ct_runtime *r,uint64_t out[4]){int rc=pc_struct_current(r);return rc?rc:pc_struct_usage(r->pc_structural,out);}
int pc_struct_owner_peek(ct_runtime *r,uint32_t slot,uint8_t out[104]){int rc=pc_struct_idle(r);if(rc)return rc;rc=pc_struct_current(r);return rc?rc:pc_struct_peek(r->pc_structural,slot,out);}
int pc_struct_owner_review(ct_runtime *r,uint64_t t,const uint8_t d[32],uint32_t decision){int rc=pc_struct_idle(r);if(rc)return rc;rc=pc_struct_current(r);return rc?rc:pc_struct_decide(r->pc_structural,t,d,decision);}
int pc_struct_owner_reap(ct_runtime *r,uint64_t t,const uint8_t d[32]){int rc=pc_struct_idle(r);if(rc)return rc;rc=pc_struct_current(r);return rc?rc:pc_struct_reap(r->pc_structural,t,d);}
