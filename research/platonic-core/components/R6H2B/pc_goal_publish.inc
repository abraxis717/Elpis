/* DEV ONLY: bounded 64-record committed catalogue and one staged PGB1 record. Operator methods only.
 * No disk, evidence enrollment, model wire, or change to CGC state. */
#define PGP_READ_SIZE (8u+PGB_SIZE)
#define PGP_CAP 64u
_Static_assert(sizeof(((ct_runtime *)0)->pc_goal_pub_history)+sizeof(((ct_runtime *)0)->pc_goal_pub_history_pad)==603544u,"catalogue layout");
/* Index is generation-1; the latest record retains the qualified head slot. */
static const uint8_t *pgp_at(const ct_runtime *r,uint64_t g){
    if(!g||g>r->pc_goal_pub_generation||r->pc_goal_pub_generation>PGP_CAP)return NULL;
    return g==r->pc_goal_pub_generation?r->pc_goal_pub_committed:r->pc_goal_pub_history[g-1];
}
static int pgp_head(const ct_runtime *r,uint64_t generation,const uint8_t prev[32]){
    static const uint8_t zero[32]={0};
    return generation==r->pc_goal_pub_generation&&!memcmp(prev,generation?r->pc_goal_pub_committed+PGB_DIGEST:zero,32);
}
static int pgp_ticket(const ct_runtime *r,uint64_t t,const uint8_t d[32]){
    return t&&t==r->pc_goal_pub_ticket&&!memcmp(d,r->pc_goal_pub_pending+PGB_DIGEST,32);
}
static void pgp_clear_pending(ct_runtime *r){
    memset(r->pc_goal_pub_pending,0,PGB_SIZE);r->pc_goal_pub_ticket=0;
}
int pc_goal_pub_stage(ct_runtime *r,const uint8_t b[PGB_SIZE],const uint8_t expected[32],uint64_t *out){
    if(!r||!b||!expected||!out)return CT_INVALID;
    int rc=pc_goal_bound_validate(r,b,expected);if(rc)return rc;
    if(r->pc_goal_pub_ticket)return CT_BUSY;
    if(r->pc_goal_pub_next==UINT64_MAX)return CT_FUEL;
    memcpy(r->pc_goal_pub_pending,b,PGB_SIZE);
    r->pc_goal_pub_ticket=++r->pc_goal_pub_next;*out=r->pc_goal_pub_ticket;return 0;
}
int pc_goal_pub_commit(ct_runtime *r,uint64_t t,const uint8_t d[32],uint64_t gen,const uint8_t prev[32]){
    if(!r||!d||!prev)return CT_INVALID;
    int rc=pc_struct_idle(r);if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    if(!pgp_ticket(r,t,d)||!pgp_head(r,gen,prev))return CT_STALE;
    if(gen==UINT64_MAX)return CT_FUEL;
    if(gen>PGP_CAP)return CT_FUEL;
    for(uint64_t g=1;g<=gen;g++)if(!memcmp(d,pgp_at(r,g)+PGB_DIGEST,32))return CT_INVALID;
    if(gen==PGP_CAP)return CT_FUEL;
    if(gen)memcpy(r->pc_goal_pub_history[gen-1],r->pc_goal_pub_committed,PGB_SIZE);
    memcpy(r->pc_goal_pub_committed,r->pc_goal_pub_pending,PGB_SIZE);
    r->pc_goal_pub_generation=gen+1;pgp_clear_pending(r);return 0;
}
int pc_goal_pub_reject(ct_runtime *r,uint64_t t,const uint8_t d[32]){
    if(!r||!d)return CT_INVALID;
    int rc=pc_struct_idle(r);if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    if(!pgp_ticket(r,t,d))return CT_STALE;
    pgp_clear_pending(r);return 0;
}
/* One shared structural allowance, even for an empty slot. An empty slot is
 * not mathematical absence. Output unchanged on every failed read. */
static int pgp_read_admit(ct_runtime *r){
    if(!r)return CT_INVALID;
    if(r->token||pc_struct_busy(r->pc_structural)||r->pc_structural_started)return CT_BUSY;
    if(!r->ledger.open)return CT_FUEL;
    int rc=tb_charge(r,(ct_turn_budget){0});if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});if(rc)return rc;
    r->pc_structural_started=1;
    return 0;
}
static void pgp_emit(uint8_t out[PGP_READ_SIZE],uint64_t g,const uint8_t *b){pgb_le64(out,g);memcpy(out+8,b,PGB_SIZE);}
int pc_goal_pub_read(ct_runtime *r,uint8_t out[PGP_READ_SIZE]){
    if(!r||!out)return CT_INVALID;
    int rc=pgp_read_admit(r);if(rc)return rc;
    const uint8_t *b=pgp_at(r,r->pc_goal_pub_generation);if(!b)return CT_INVALID;
    pgp_emit(out,r->pc_goal_pub_generation,b);return 0;
}
/* Generation requires the exact digest to prevent stale-index substitution after rotation. */
int pc_goal_pub_read_at(ct_runtime *r,uint64_t g,const uint8_t d[32],uint8_t out[PGP_READ_SIZE]){
    if(!r||!d||!out)return CT_INVALID;
    int rc=pgp_read_admit(r);if(rc)return rc;
    const uint8_t *b=pgp_at(r,g);if(!b)return CT_INVALID;
    if(memcmp(d,b+PGB_DIGEST,32))return CT_STALE;
    pgp_emit(out,g,b);return 0;
}
/* At most 64 digest comparisons. A miss means not retained, not mathematical impossibility. */
int pc_goal_pub_find(ct_runtime *r,const uint8_t d[32],uint8_t out[PGP_READ_SIZE]){
    if(!r||!d||!out)return CT_INVALID;
    int rc=pgp_read_admit(r);if(rc)return rc;
    if(r->pc_goal_pub_generation>PGP_CAP)return CT_INVALID;
    for(uint64_t g=1;g<=r->pc_goal_pub_generation;g++){
        const uint8_t *b=pgp_at(r,g);
        if(!memcmp(d,b+PGB_DIGEST,32)){pgp_emit(out,g,b);return 0;}
    }
    return CT_INVALID;
}
