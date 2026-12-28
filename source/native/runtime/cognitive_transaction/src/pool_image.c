/* SPDX-License-Identifier: Apache-2.0
 * Private owning translation unit, replacing cgc_pool.c in this candidate only. */
#include "cgc_pool.c"
#include "shadow.h"
int ct_cgp_copy(cgp_pool *d,const cgp_pool *s){
    if(!d||!s||d==s||d->capacity!=s->capacity)return 0;
    memcpy(d,s,bytes(s->capacity));return 1;
}

#include <stdint.h>
#include <stddef.h>

/* Allocation-free CGC pool payload prediction. */
int ct_pool_payload_plan(uint32_t capacity,size_t *out)
{
    if(!out||!capacity||capacity>CGP_MAX_CAPACITY)
        return 0;

    /* Reuse the native pool's canonical layout function.
       Capacity is bounded by the constructor's own limit. */
    size_t result=bytes(capacity);

    if(result<sizeof(cgp_pool))return 0;

    *out=result;
    return 1;
}
