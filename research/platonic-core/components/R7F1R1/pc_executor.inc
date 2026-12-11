/* Private DEV coordinator seam. No caller-supplied proofs, no publication. */
#define PCO_RAW 2566u
#define PCO_SIZE 2820u
#define PCO_DIGEST 2788u
extern int pc_orch_prepare(const uint8_t in[PCO_RAW],uint8_t out[280]);
extern int pc_orch_execute(const uint8_t in[PCO_RAW],const uint8_t records[2*PGB_SIZE],uint8_t out[2244]);
static const uint32_t pco_reservation[5]={4096,8192,524288,131072,128};
static uint32_t pco_u32(const uint8_t *p){return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static void pco_put32(uint8_t *p,uint32_t x){for(unsigned i=0;i<4;i++)p[i]=(uint8_t)(x>>(8*i));}
/* The outer coordinator has already admitted the entire batch. Never call the
 * per-goal admission function a second time or reset the shared turn slot. */
static int pco_issue(const uint8_t metadata[144],const uint8_t q[140],uint8_t b[PGB_SIZE]){
    memset(b,0,PGB_SIZE);memcpy(b,"PGB1",4);memcpy(b+4,metadata,144);memcpy(b+PGB_Q,q,140);
    if(pc_goal_execute(q,b+PGB_R))return CT_INVALID;
    pgb_hash("elpis.platonic.goal.record.v1",b,PGB_DIGEST,b+PGB_DIGEST);return 0;
}
int pc_executor_call(ct_runtime *r,const uint8_t q[PCO_RAW],const uint32_t allowance[5],uint8_t out[PCO_SIZE]){
    if(!r||!q||!allowance||!out)return CT_INVALID;
    if(r->token||pc_struct_busy(r->pc_structural)||r->pc_structural_started)return CT_BUSY;
    if(!r->ledger.open)return CT_FUEL;
    int rc=tb_charge(r,(ct_turn_budget){0});if(rc)return rc;
    rc=pc_struct_current(r);if(rc)return rc;
    for(unsigned i=0;i<5;i++)if(allowance[i]<pco_reservation[i])return CT_FUEL;
    /* Three native read units: two goal executions and one task execution.
     * One shared structural slot for the entire batch, consumed before parsing. */
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=3}});if(rc)return rc;
    r->pc_structural_started=1;
    uint8_t v[PCO_SIZE]={0},records[2*PGB_SIZE],source[1029];
    if(pc_orch_prepare(q,v+264))return CT_INVALID;
    memcpy(v,"PCO1",4);rc=pc_struct_scope(r->pc_structural,v+4);if(rc)return rc;
    const elpis_ecs_c_session_coordinate *c=&r->pc_structural_pin;
    memcpy(v+36,c->session,32);pgb_le64(v+68,c->instance);pgb_le64(v+76,c->generation);memcpy(v+84,c->state_root,32);
    if(pc_goal_source(pco_u32(q),source))return CT_INVALID;
    pgb_hash("elpis.platonic.goal.source.v1",source,sizeof source,v+116);
    pgb_hash("elpis.platonic.executor.task.v1",q,PCO_RAW,v+148);
    for(unsigned i=0;i<5;i++)pco_put32(v+180+4*i,pco_reservation[i]);
    for(unsigned h=0;h<2;h++){
        uint8_t *b=records+h*PGB_SIZE;rc=pco_issue(v+4,v+264+140*h,b);if(rc)return rc;
        memcpy(v+200+h*32,b+PGB_DIGEST,32);
    }
    if(pc_orch_execute(q,records,v+544))return CT_INVALID;
    /* Audit actual emitted counters against the static bounds. The kernel's
     * own loops and source fuel enforce these limits before output. */
    uint32_t closures=0,joint=0,visits=0,pairs=0,nodes=0;
    for(unsigned h=0;h<2;h++)closures+=pco_u32(records+h*PGB_SIZE+PGB_R+16);
    for(unsigned i=0;i<64;i++){const uint8_t *p=v+544+708+24*i;joint+=p[9];nodes+=p[11];pairs+=(uint32_t)p[13]+256u*p[14];visits+=pco_u32(p+20);}
    if(closures>4096||joint>8192||visits>524288||pairs>65536||nodes>128)return CT_FUEL;
    pgb_hash("elpis.platonic.executor.record.v1",v,PCO_DIGEST,v+PCO_DIGEST);memcpy(out,v,sizeof v);return 0;
}
