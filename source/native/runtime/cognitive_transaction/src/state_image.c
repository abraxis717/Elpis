/* SPDX-License-Identifier: Apache-2.0
 * Private owning translation unit: compile instead of (not alongside) the
 * pinned geodome_state.c. The original implementation is included verbatim. */
#include "geodome_state.c"
#include "shadow.h"
int ct_gds_copy(gds_state *d,const gds_state *s){
    if(!d||!s||d==s||d->capacity!=s->capacity||d->width!=s->width||d->precision!=s->precision||d->bytes!=s->bytes)return 0;
    d->owner=s->owner;d->epoch=s->epoch;d->count=s->count;d->free_count=s->free_count;
    memcpy(d->values,s->values,s->bytes);memcpy(d->stage,s->stage,s->bytes);
    memcpy(d->generation,s->generation,s->capacity*sizeof(*s->generation));
    memcpy(d->slot_owner,s->slot_owner,s->capacity*sizeof(*s->slot_owner));
    memcpy(d->vertex_slot,s->vertex_slot,GD_VERTICES*sizeof(*s->vertex_slot));
    memcpy(d->free_slots,s->free_slots,s->capacity*sizeof(*s->free_slots));
    memcpy(d->dest,s->dest,s->capacity*sizeof(*s->dest));memcpy(d->seen,s->seen,s->capacity);
    return 1;
}

#include <stdint.h>
#include <stddef.h>

/* Checked component payload arithmetic. */
static int r1d_add(size_t *total,size_t value)
{
    if(value>SIZE_MAX-*total)return 0;
    *total+=value;
    return 1;
}

static int r1d_array(size_t *total,size_t count,size_t width)
{
    if(width && count>SIZE_MAX/width)return 0;
    return r1d_add(total,count*width);
}

/* Allocation-free Geodome state payload prediction. */
int ct_state_payload_plan(
    uint32_t width,uint32_t capacity,size_t *out)
{
    if(!out||!width||width>GDS_MAX_WIDTH||
       !capacity||capacity>GDS_MAX_CAPACITY)
        return 0;

    size_t total=sizeof(gds_state);

    /* Production coordinator uses GDS_F64. */
    size_t stride=(size_t)width*sizeof(double);

    if(!r1d_array(&total,capacity,stride)||
       !r1d_array(&total,capacity,stride)||
       !r1d_array(&total,capacity,
           sizeof(((gds_state*)0)->generation[0]))||
       !r1d_array(&total,capacity,
           sizeof(((gds_state*)0)->slot_owner[0]))||
       !r1d_array(&total,GD_VERTICES,
           sizeof(((gds_state*)0)->vertex_slot[0]))||
       !r1d_array(&total,capacity,
           sizeof(((gds_state*)0)->free_slots[0]))||
       !r1d_array(&total,capacity,
           sizeof(((gds_state*)0)->dest[0]))||
       !r1d_array(&total,capacity,
           sizeof(((gds_state*)0)->seen[0])))
        return 0;

    *out=total;
    return 1;
}
