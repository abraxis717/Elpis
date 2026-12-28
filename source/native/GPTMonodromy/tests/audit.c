/* GNU ld qualification only. Count native allocator and inference entries
 * between the actual nanoGPT caller's entry and return on this thread. */
#include "bridge.h"
#include "nanogpt.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
static _Thread_local unsigned active,calls,allocations,inferences;
void *__real_malloc(size_t);
void *__real_calloc(size_t,size_t);
void *__real_realloc(void *,size_t);
void *__wrap_malloc(size_t n){allocations+=active;return __real_malloc(n);}
void *__wrap_calloc(size_t n,size_t s){allocations+=active;return __real_calloc(n,s);}
void *__wrap_realloc(void *p,size_t n){allocations+=active;return __real_realloc(p,n);}
#define ARGS const ngpt_weights *w,const uint8_t *e,unsigned n,ngpt_scratch *s,ngpt_decision *d
ngpt_status __real_ngpt_infer(ARGS);
ngpt_status __wrap_ngpt_infer(ARGS){
    inferences+=active;
    return __real_ngpt_infer(w,e,n,s,d);
}
#define READ_ARGS const ct_runtime *r,const eve_coordinate *c,const eve_locator *l,const eve_key *k,const m0_request *w,m0_view *o
int __real_ngpt_address_read(READ_ARGS);
int __wrap_ngpt_address_read(READ_ARGS){
    assert(!active);
    active=1;
    int rc=__real_ngpt_address_read(r,c,l,k,w,o);
    active=0;
    assert(!allocations&&!inferences);
    if(++calls==3584)fprintf(stderr,"M0_AUDIT reads>=3584 allocations=0 inference=0\n");
    return rc;
}
