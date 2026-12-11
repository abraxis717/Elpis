/* DEV current-owner content commitment. Not evidence, signature or publication. */
#include "elpis/sha256.h"
#define PGB_SIZE 9580u
#define PGB_Q 148u
#define PGB_R 288u
#define PGB_DIGEST 9548u
extern int pc_goal_source(uint32_t id,uint8_t out[1029]);
extern int pc_struct_scope(const void *,uint8_t out[32]);
static void pgb_hash(const char *domain,const uint8_t *p,size_t n,uint8_t out[32]){
    elpis_sha256_ctx h;elpis_sha256_init(&h);elpis_sha256_update(&h,domain,strlen(domain));elpis_sha256_update(&h,p,n);elpis_sha256_final(&h,out);
}
static void pgb_le64(uint8_t *p,uint64_t x){for(unsigned i=0;i<8;i++)p[i]=(uint8_t)(x>>(8*i));}
int pc_goal_bound_call(ct_runtime *r,const uint8_t q[140],uint8_t out[PGB_SIZE]){
    if(!r||!q||!out)return CT_INVALID;
    uint8_t b[PGB_SIZE]={0},source[1029];
    int rc=pc_goal_owner_call(r,q,b+PGB_R);if(rc)return rc;
    rc=pc_struct_scope(r->pc_structural,b+4);if(rc)return rc;
    const elpis_ecs_c_session_coordinate *c=&r->pc_structural_pin;
    memcpy(b,"PGB1",4);memcpy(b+36,c->session,32);pgb_le64(b+68,c->instance);pgb_le64(b+76,c->generation);memcpy(b+84,c->state_root,32);
    uint32_t id=(uint32_t)q[4]|((uint32_t)q[5]<<8)|((uint32_t)q[6]<<16)|((uint32_t)q[7]<<24);
    if(pc_goal_source(id,source))return CT_INVALID;
    pgb_hash("elpis.platonic.goal.source.v1",source,sizeof source,b+116);
    memcpy(b+PGB_Q,q,140);pgb_hash("elpis.platonic.goal.record.v1",b,PGB_DIGEST,b+PGB_DIGEST);
    memcpy(out,b,sizeof b);return 0;
}
/* Separate turn, same allowance as discovery. Replay first, so even malformed
 * records with a valid embedded query consume the allowance. Expected digest
 * must be retained by trusted caller, not obtained from an untrusted record. */
int pc_goal_bound_validate(ct_runtime *r,const uint8_t b[PGB_SIZE],const uint8_t expected[32]){
    if(!r||!b||!expected)return CT_INVALID;
    uint8_t actual[PGB_SIZE];int rc=pc_goal_bound_call(r,b+PGB_Q,actual);if(rc)return rc;
    return memcmp(actual,b,sizeof actual)||memcmp(actual+PGB_DIGEST,expected,32)?CT_STALE:0;
}
