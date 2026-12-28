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


/*
 * Sparse execution image.
 *
 * scratch->values: slot-indexed numerical images
 * scratch->seen: persistent dirty bitmap
 * scratch->free_slots: cumulative dirty slot list
 * scratch->slot_owner: batch duplicate markers
 * scratch->stage: conversion scratch
 * scratch->dest: current batch destinations
 * scratch->count: cumulative dirty count
 *
 * No scratch topology is authoritative.
 */

static int ct_gds_overlay_valid(
    const ct_gds_overlay *o)
{
    if(!o || o->ready!=1u ||
       !o->live || !o->scratch ||
       o->live==o->scratch)
        return 0;

    const gds_state *l=o->live;
    const gds_state *s=o->scratch;

    return l->owner==o->owner &&
           l->epoch==o->epoch &&
           l->capacity==s->capacity &&
           l->width==s->width &&
           l->precision==s->precision &&
           l->stride==s->stride &&
           l->bytes==s->bytes &&
           s->count<=s->capacity;
}

int ct_gds_overlay_begin(
    ct_gds_overlay *o,
    const gds_state *live,
    gds_state *scratch)
{
    if(!o || o->ready ||
       !live || !scratch || live==scratch ||
       live->capacity!=scratch->capacity ||
       live->width!=scratch->width ||
       live->precision!=scratch->precision ||
       live->stride!=scratch->stride ||
       live->bytes!=scratch->bytes)
        return 0;

    /*
     * Initialize bookkeeping only.
     * Do not copy numerical values or topology.
     */
    memset(scratch->seen,0,scratch->capacity);

    memset(
        scratch->slot_owner,
        0,
        scratch->capacity *
        sizeof(*scratch->slot_owner)
    );

    scratch->count=0;

    *o=(ct_gds_overlay){
        .live=live,
        .scratch=scratch,
        .owner=live->owner,
        .epoch=live->epoch,
        .ready=1u
    };

    return 1;
}

gds_status ct_gds_overlay_read(
    const ct_gds_overlay *o,
    const gds_handle *h,
    double *out,
    uint32_t width)
{
    if(!ct_gds_overlay_valid(o) ||
       !h || !out || width!=o->live->width)
        return GDS_RANGE;

    gds_status rc=validate(o->live,h);

    if(rc!=GDS_OK)
        return rc;

    const gds_state *s=o->scratch;

    if(!s->seen[h->slot])
        return gds_read(o->live,h,out,width);

    const unsigned char *src=
        s->values+h->slot*s->stride;

    if(s->precision==GDS_F64){
        memcpy(out,src,s->stride);
    }else{
        for(uint32_t j=0;j<width;j++){
            float f;
            memcpy(
                &f,
                src+j*sizeof(f),
                sizeof(f)
            );
            out[j]=(double)f;
        }
    }

    return GDS_OK;
}

gds_status ct_gds_overlay_write(
    ct_gds_overlay *o,
    const gds_handle *handles,
    const double *rows,
    uint32_t count,
    uint32_t width)
{
    if(!ct_gds_overlay_valid(o) ||
       !handles || !rows || !count ||
       count>GDS_MAX_BATCH ||
       width!=o->live->width)
        return GDS_RANGE;

    gds_state *s=o->scratch;

    if(s->precision==GDS_F32 &&
       fegetround()!=FE_TONEAREST)
        return GDS_FP_ENV;

    if(count>s->capacity)
        return GDS_DUPLICATE;

    gds_status rc=GDS_OK;
    uint32_t prepared=0;
    uint32_t added=0;

    /*
     * Validate and convert the entire batch
     * before changing the cumulative overlay.
     */
    for(uint32_t i=0;i<count;i++){
        rc=validate(o->live,&handles[i]);

        if(rc!=GDS_OK)
            goto done;

        uint32_t slot=handles[i].slot;

        if(s->slot_owner[slot]){
            rc=GDS_DUPLICATE;
            goto done;
        }

        s->slot_owner[slot]=1u;
        s->dest[prepared++]=slot;

        rc=convert(
            s,
            s->stage+(size_t)i*s->stride,
            rows+(size_t)i*width
        );

        if(rc!=GDS_OK)
            goto done;

        if(!s->seen[slot])
            added++;
    }

    if(added>s->capacity-s->count){
        rc=GDS_INVARIANT;
        goto done;
    }

    /*
     * Batch publication into private scratch.
     * Nothing below this point can refuse.
     */
    for(uint32_t i=0;i<count;i++){
        uint32_t slot=s->dest[i];

        memcpy(
            s->values+(size_t)slot*s->stride,
            s->stage+(size_t)i*s->stride,
            s->stride
        );

        if(!s->seen[slot]){
            s->seen[slot]=1u;
            s->free_slots[s->count++]=slot;
        }
    }

done:
    for(uint32_t i=0;i<prepared;i++)
        s->slot_owner[s->dest[i]]=0u;

    memset(
        s->dest,
        0,
        (size_t)prepared*sizeof(*s->dest)
    );

    memset(
        s->stage,
        0,
        (size_t)count*s->stride
    );

    return rc;
}

int ct_gds_overlay_publish_ready(
    const ct_gds_overlay *o)
{
    if(!ct_gds_overlay_valid(o))
        return 0;

    const gds_state *l=o->live;
    const gds_state *s=o->scratch;

    if(s->count>l->count)
        return 0;

    for(uint32_t i=0;i<s->count;i++){
        uint32_t slot=s->free_slots[i];

        if(slot>=l->capacity ||
           !s->seen[slot] ||
           s->slot_owner[slot])
            return 0;

        uint32_t vertex=l->slot_owner[slot];

        if(vertex>=GD_VERTICES ||
           l->vertex_slot[vertex]!=slot)
            return 0;
    }

    return 1;
}

/*
 * Infallible publication.
 *
 * Caller must establish publish readiness,
 * exact live-bank identity and exclusive ownership
 * before the final fallible evidence commit.
 */
void ct_gds_overlay_publish(
    ct_gds_overlay *o,
    gds_state *live)
{
    gds_state *s=o->scratch;

    for(uint32_t i=0;i<s->count;i++){
        uint32_t slot=s->free_slots[i];

        memcpy(
            live->values+(size_t)slot*live->stride,
            s->values+(size_t)slot*s->stride,
            live->stride
        );
    }
}

void ct_gds_overlay_discard(
    ct_gds_overlay *o)
{
    if(o)
        memset(o,0,sizeof(*o));
}

uint32_t ct_gds_overlay_dirty(
    const ct_gds_overlay *o)
{
    return ct_gds_overlay_valid(o)
        ? o->scratch->count
        : 0u;
}



/*
 * Compact numerical workspace.
 *
 * No vertex map, generation array, free-slot
 * topology, owner allocation or state identity.
 */

struct ct_gds_workspace {
    uint32_t capacity, width, precision, count;
    uint32_t busy;
    size_t stride, bytes;

    unsigned char *values, *stage;
    unsigned char *seen, *duplicate;
    uint32_t *dirty_slots, *dest;
};

int ct_gds_workspace_plan(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    size_t *out)
{
    if(!out || !width || width>GDS_MAX_WIDTH ||
       !capacity || capacity>GDS_MAX_CAPACITY ||
       (precision!=GDS_F32 && precision!=GDS_F64))
        return 0;

    size_t stride=(size_t)width*
        (precision==GDS_F32 ? sizeof(float)
                            : sizeof(double));

    size_t total=sizeof(ct_gds_workspace);

    if(!r1d_array(&total,capacity,stride) ||
       !r1d_array(&total,capacity,stride) ||
       !r1d_array(&total,capacity,sizeof(uint32_t)) ||
       !r1d_array(&total,capacity,sizeof(uint32_t)) ||
       !r1d_array(&total,capacity,1u) ||
       !r1d_array(&total,capacity,1u))
        return 0;

    *out=total;
    return 1;
}

void ct_gds_workspace_destroy(
    ct_gds_workspace *s)
{
    if(!s)
        return;

    free(s->values);
    free(s->stage);
    free(s->seen);
    free(s->duplicate);
    free(s->dirty_slots);
    free(s->dest);
    free(s);
}

gds_status ct_gds_workspace_create(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    ct_gds_workspace **out)
{
    size_t planned;

    if(!out ||
       !ct_gds_workspace_plan(
           width,precision,capacity,&planned))
        return GDS_RANGE;

    ct_gds_workspace *s=calloc(1,sizeof(*s));

    if(!s)
        return GDS_ALLOC;

    s->capacity=capacity;
    s->width=width;
    s->precision=(uint32_t)precision;

    s->stride=(size_t)width*
        (precision==GDS_F32 ? sizeof(float)
                            : sizeof(double));

    s->bytes=(size_t)capacity*s->stride;

    s->values=malloc(s->bytes);
    s->stage=malloc(s->bytes);

    s->seen=calloc(capacity,1u);
    s->duplicate=calloc(capacity,1u);

    s->dirty_slots=malloc(
        (size_t)capacity*sizeof(*s->dirty_slots));

    s->dest=malloc(
        (size_t)capacity*sizeof(*s->dest));

    if(!s->values || !s->stage ||
       !s->seen || !s->duplicate ||
       !s->dirty_slots || !s->dest){
        ct_gds_workspace_destroy(s);
        return GDS_ALLOC;
    }

    *out=s;
    return GDS_OK;
}


static int ct_gds_compact_valid(
    const ct_gds_compact *o)
{
    if(!o || o->ready!=1u ||
       !o->live || !o->scratch ||
       o->scratch->busy!=1u)
        return 0;

    const gds_state *l=o->live;
    const ct_gds_workspace *s=o->scratch;

    return l->owner==o->owner &&
           l->epoch==o->epoch &&
           l->capacity==s->capacity &&
           l->width==s->width &&
           l->precision==s->precision &&
           l->stride==s->stride &&
           l->bytes==s->bytes &&
           s->count<=s->capacity;
}

int ct_gds_compact_begin(
    ct_gds_compact *o,
    const gds_state *live,
    ct_gds_workspace *scratch)
{
    if(!o || o->ready ||
       !live || !scratch || scratch->busy ||
       live->capacity!=scratch->capacity ||
       live->width!=scratch->width ||
       live->precision!=scratch->precision ||
       live->stride!=scratch->stride ||
       live->bytes!=scratch->bytes)
        return 0;

    /*
     * Initialize bookkeeping only.
     * Do not copy numerical values or topology.
     */
    memset(scratch->seen,0,scratch->capacity);

    memset(
        scratch->duplicate,
        0,
        scratch->capacity *
        sizeof(*scratch->duplicate)
    );

    scratch->count=0;
    scratch->busy=1u;

    *o=(ct_gds_compact){
        .live=live,
        .scratch=scratch,
        .owner=live->owner,
        .epoch=live->epoch,
        .ready=1u
    };

    return 1;
}

gds_status ct_gds_compact_read(
    const ct_gds_compact *o,
    const gds_handle *h,
    double *out,
    uint32_t width)
{
    if(!ct_gds_compact_valid(o) ||
       !h || !out || width!=o->live->width)
        return GDS_RANGE;

    gds_status rc=validate(o->live,h);

    if(rc!=GDS_OK)
        return rc;

    const ct_gds_workspace *s=o->scratch;

    if(!s->seen[h->slot])
        return gds_read(o->live,h,out,width);

    const unsigned char *src=
        s->values+h->slot*s->stride;

    if(s->precision==GDS_F64){
        memcpy(out,src,s->stride);
    }else{
        for(uint32_t j=0;j<width;j++){
            float f;
            memcpy(
                &f,
                src+j*sizeof(f),
                sizeof(f)
            );
            out[j]=(double)f;
        }
    }

    return GDS_OK;
}

gds_status ct_gds_compact_write(
    ct_gds_compact *o,
    const gds_handle *handles,
    const double *rows,
    uint32_t count,
    uint32_t width)
{
    if(!ct_gds_compact_valid(o) ||
       !handles || !rows || !count ||
       count>GDS_MAX_BATCH ||
       width!=o->live->width)
        return GDS_RANGE;

    ct_gds_workspace *s=o->scratch;

    if(s->precision==GDS_F32 &&
       fegetround()!=FE_TONEAREST)
        return GDS_FP_ENV;

    if(count>s->capacity)
        return GDS_DUPLICATE;

    gds_status rc=GDS_OK;
    uint32_t prepared=0;
    uint32_t added=0;

    /*
     * Validate and convert the entire batch
     * before changing the cumulative overlay.
     */
    for(uint32_t i=0;i<count;i++){
        rc=validate(o->live,&handles[i]);

        if(rc!=GDS_OK)
            goto done;

        uint32_t slot=handles[i].slot;

        if(s->duplicate[slot]){
            rc=GDS_DUPLICATE;
            goto done;
        }

        s->duplicate[slot]=1u;
        s->dest[prepared++]=slot;

        rc=convert(
            o->live,
            s->stage+(size_t)i*s->stride,
            rows+(size_t)i*width
        );

        if(rc!=GDS_OK)
            goto done;

        if(!s->seen[slot])
            added++;
    }

    if(added>s->capacity-s->count){
        rc=GDS_INVARIANT;
        goto done;
    }

    /*
     * Batch publication into private scratch.
     * Nothing below this point can refuse.
     */
    for(uint32_t i=0;i<count;i++){
        uint32_t slot=s->dest[i];

        memcpy(
            s->values+(size_t)slot*s->stride,
            s->stage+(size_t)i*s->stride,
            s->stride
        );

        if(!s->seen[slot]){
            s->seen[slot]=1u;
            s->dirty_slots[s->count++]=slot;
        }
    }

done:
    for(uint32_t i=0;i<prepared;i++)
        s->duplicate[s->dest[i]]=0u;

    memset(
        s->dest,
        0,
        (size_t)prepared*sizeof(*s->dest)
    );

    memset(
        s->stage,
        0,
        (size_t)count*s->stride
    );

    return rc;
}

int ct_gds_compact_publish_ready(
    const ct_gds_compact *o)
{
    if(!ct_gds_compact_valid(o))
        return 0;

    const gds_state *l=o->live;
    const ct_gds_workspace *s=o->scratch;

    if(s->count>l->count)
        return 0;

    for(uint32_t i=0;i<s->count;i++){
        uint32_t slot=s->dirty_slots[i];

        if(slot>=l->capacity ||
           !s->seen[slot] ||
           s->duplicate[slot])
            return 0;

        uint32_t vertex=l->slot_owner[slot];

        if(vertex>=GD_VERTICES ||
           l->vertex_slot[vertex]!=slot)
            return 0;
    }

    return 1;
}

/*
 * Infallible publication.
 *
 * Caller must establish publish readiness,
 * exact live-bank identity and exclusive ownership
 * before the final fallible evidence commit.
 */
void ct_gds_compact_publish(
    ct_gds_compact *o,
    gds_state *live)
{
    ct_gds_workspace *s=o->scratch;

    for(uint32_t i=0;i<s->count;i++){
        uint32_t slot=s->dirty_slots[i];

        memcpy(
            live->values+(size_t)slot*live->stride,
            s->values+(size_t)slot*s->stride,
            live->stride
        );
    }
}

void ct_gds_compact_discard(
    ct_gds_compact *o)
{
    if(o){
        if(o->ready==1u && o->scratch)
            o->scratch->busy=0u;
        memset(o,0,sizeof(*o));
    }
}

uint32_t ct_gds_compact_dirty(
    const ct_gds_compact *o)
{
    return ct_gds_compact_valid(o)
        ? o->scratch->count
        : 0u;
}



/*
 * Independent prospective topology workspace.
 *
 * Reservations contain complete prospective handles.
 * Numerical rows use the original GDS conversion
 * function and native storage precision.
 */

struct ct_gds_enrollment_workspace {
    uint32_t capacity, width, precision;
    uint32_t count, busy;
    size_t stride;
    gds_handle *handles;
    unsigned char *rows;
};

int ct_gds_enrollment_plan(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    size_t *out)
{
    if(!out || !width || width>GDS_MAX_WIDTH ||
       !capacity || capacity>GDS_MAX_CAPACITY ||
       (precision!=GDS_F32 && precision!=GDS_F64))
        return 0;

    size_t stride=(size_t)width*
        (precision==GDS_F32 ? sizeof(float)
                            : sizeof(double));

    size_t total=sizeof(ct_gds_enrollment_workspace);

    if(!r1d_array(&total,capacity,sizeof(gds_handle)) ||
       !r1d_array(&total,capacity,stride))
        return 0;

    *out=total;
    return 1;
}

void ct_gds_enrollment_destroy(
    ct_gds_enrollment_workspace *s)
{
    if(!s)
        return;

    free(s->handles);
    free(s->rows);
    free(s);
}

gds_status ct_gds_enrollment_create(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    ct_gds_enrollment_workspace **out)
{
    size_t planned;

    if(!out ||
       !ct_gds_enrollment_plan(
           width,precision,capacity,&planned))
        return GDS_RANGE;

    ct_gds_enrollment_workspace *s=
        calloc(1,sizeof(*s));

    if(!s)
        return GDS_ALLOC;

    s->capacity=capacity;
    s->width=width;
    s->precision=(uint32_t)precision;

    s->stride=(size_t)width*
        (precision==GDS_F32 ? sizeof(float)
                            : sizeof(double));

    s->handles=malloc(
        (size_t)capacity*sizeof(*s->handles));

    s->rows=malloc(
        (size_t)capacity*s->stride);

    if(!s->handles || !s->rows){
        ct_gds_enrollment_destroy(s);
        return GDS_ALLOC;
    }

    *out=s;
    return GDS_OK;
}

static int ct_gds_enrollment_valid(
    const ct_gds_enrollment *o)
{
    if(!o || o->ready!=1u ||
       !o->live || !o->scratch)
        return 0;

    const gds_state *l=o->live;
    const ct_gds_enrollment_workspace *s=o->scratch;

    return s->busy==1u &&
           o->owner==l->owner &&
           o->epoch==l->epoch &&
           o->count==l->count &&
           o->free_count==l->free_count &&
           l->count<=l->capacity &&
           l->free_count==l->capacity-l->count &&
           s->capacity==l->capacity &&
           s->width==l->width &&
           s->precision==l->precision &&
           s->stride==l->stride &&
           s->count<=s->capacity &&
           s->count<=o->free_count;
}

int ct_gds_enrollment_begin(
    ct_gds_enrollment *o,
    const gds_state *live,
    ct_gds_enrollment_workspace *scratch)
{
    if(!o || o->ready || !live ||
       !scratch || scratch->busy ||
       scratch->capacity!=live->capacity ||
       scratch->width!=live->width ||
       scratch->precision!=live->precision ||
       scratch->stride!=live->stride ||
       live->count>live->capacity ||
       live->free_count!=live->capacity-live->count)
        return 0;

    scratch->count=0;
    scratch->busy=1u;

    ct_gds_enrollment next={
        .live=live,
        .scratch=scratch,
        .owner=live->owner,
        .epoch=live->epoch,
        .count=live->count,
        .free_count=live->free_count,
        .ready=1u
    };

    *o=next;
    return 1;
}

gds_status ct_gds_enrollment_prepare(
    ct_gds_enrollment *o,
    uint32_t vertex,
    const double *row,
    uint32_t width,
    gds_handle *out)
{
    if(!ct_gds_enrollment_valid(o) ||
       !row || !out ||
       vertex>=GD_VERTICES ||
       width!=o->live->width)
        return GDS_RANGE;

    const gds_state *l=o->live;
    ct_gds_enrollment_workspace *s=o->scratch;

    if(l->vertex_slot[vertex]!=GD_NONE)
        return GDS_ALREADY;

    for(uint32_t i=0;i<s->count;i++){
        if(s->handles[i].vertex==vertex)
            return GDS_ALREADY;
    }

    if(s->count>=l->capacity-l->count)
        return GDS_LIMIT;

    if(s->count>=l->free_count)
        return GDS_INVARIANT;

    uint32_t slot=
        l->free_slots[l->free_count-1u-s->count];

    if(slot>=l->capacity ||
       l->slot_owner[slot]!=GD_NONE)
        return GDS_INVARIANT;

    if(l->generation[slot]==UINT64_MAX)
        return GDS_EXHAUSTED;

    for(uint32_t i=0;i<s->count;i++){
        if(s->handles[i].slot==slot)
            return GDS_INVARIANT;
    }

    if(l->precision==GDS_F32 &&
       fegetround()!=FE_TONEAREST)
        return GDS_FP_ENV;

    /*
     * Conversion may refuse. Do not advance
     * the reservation count until it succeeds.
     */
    gds_status rc=convert(
        l,s->rows+(size_t)s->count*s->stride,row);

    if(rc!=GDS_OK)
        return rc;

    gds_handle h=make_handle(l,vertex,slot);
    h.generation++;

    s->handles[s->count]=h;
    s->count++;

    *out=h;
    return GDS_OK;
}

gds_status ct_gds_enrollment_handle_of(
    const ct_gds_enrollment *o,
    uint32_t vertex,
    gds_handle *out)
{
    if(!ct_gds_enrollment_valid(o) ||
       !out || vertex>=GD_VERTICES)
        return GDS_RANGE;

    gds_status rc=gds_handle_of(
        o->live,vertex,out);

    if(rc!=GDS_NONRESIDENT)
        return rc;

    const ct_gds_enrollment_workspace *s=o->scratch;

    for(uint32_t i=0;i<s->count;i++){
        if(s->handles[i].vertex==vertex){
            *out=s->handles[i];
            return GDS_OK;
        }
    }

    return GDS_NONRESIDENT;
}

int ct_gds_enrollment_publish_ready(
    const ct_gds_enrollment *o)
{
    if(!ct_gds_enrollment_valid(o))
        return 0;

    const gds_state *l=o->live;
    const ct_gds_enrollment_workspace *s=o->scratch;

    for(uint32_t i=0;i<s->count;i++){

        const gds_handle *h=&s->handles[i];

        uint32_t slot=
            l->free_slots[l->free_count-1u-i];

        if(slot>=l->capacity ||
           h->slot!=slot ||
           h->vertex>=GD_VERTICES ||
           h->owner!=l->owner ||
           h->epoch!=l->epoch ||
           l->generation[slot]==UINT64_MAX ||
           h->generation!=l->generation[slot]+1u ||
           l->slot_owner[slot]!=GD_NONE ||
           l->vertex_slot[h->vertex]!=GD_NONE)
            return 0;

        for(uint32_t j=0;j<i;j++){
            if(s->handles[j].vertex==h->vertex ||
               s->handles[j].slot==h->slot)
                return 0;
        }
    }

    return 1;
}

/*
 * Infallible publication.
 *
 * Caller must establish readiness, exact live
 * identity and exclusive ownership before the
 * final fallible evidence commit.
 */
void ct_gds_enrollment_publish(
    ct_gds_enrollment *o,
    gds_state *live)
{
    ct_gds_enrollment_workspace *s=o->scratch;

    for(uint32_t i=0;i<s->count;i++){

        const gds_handle *h=&s->handles[i];

        live->free_count--;
        live->vertex_slot[h->vertex]=h->slot;
        live->slot_owner[h->slot]=h->vertex;
        live->generation[h->slot]=h->generation;
        live->count++;

        memcpy(
            live->values+(size_t)h->slot*live->stride,
            s->rows+(size_t)i*s->stride,
            live->stride);
    }
}

void ct_gds_enrollment_discard(
    ct_gds_enrollment *o)
{
    if(!o)
        return;

    if(o->ready==1u && o->scratch){
        o->scratch->count=0;
        o->scratch->busy=0;
    }

    memset(o,0,sizeof(*o));
}

uint32_t ct_gds_enrollment_count(
    const ct_gds_enrollment *o)
{
    return ct_gds_enrollment_valid(o)?
        o->scratch->count:0u;
}
