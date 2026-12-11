/* SPDX-License-Identifier: Apache-2.0 */
/* Build the exact pinned pool in a DEV-only translation unit. Do not separately
 * link cgc_pool.c; no production ABI changes or raw resident pointer export. */
#include "pool_image.c"
#include "pc_pool_dev.h"
cgr_status pc_pool_replace_pending(cgp_pool *p,const cgp_handle *h,uint64_t revision,
 uint64_t observation,unsigned step,const double raw[CGR_PARAMS],const double replacement[CGR_PARAMS]){
    if(!raw||!replacement||!observation||step>=CGR_STEPS||fegetround()!=FE_TONEAREST)return CGR_INVALID;
    if(!valid(p,h))return CGR_STATE;
    cgr_cell *c=&p->slots[h->slot].cell;
    if(c->revision!=revision||c->staged_observation!=observation||!c->active||!c->observed||!c->proposed||c->consolidated||c->steps!=step||memcmp(c->proposal,raw,sizeof c->proposal))return CGR_STATE;
    for(unsigned i=0;i<CGR_PARAMS;i++)if(!isfinite(replacement[i]))return CGR_NONFINITE;
    memcpy(c->proposal,replacement,sizeof c->proposal);return CGR_OK;
}
cgr_status pc_pool_test_image(const cgp_pool *p,unsigned char *out,size_t n){
    if(!p||!out||n!=bytes(p->capacity))return CGR_INVALID;
    memcpy(out,p,n);return CGR_OK;
}
