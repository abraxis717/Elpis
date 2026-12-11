#ifndef PC_STRUCT_H
#define PC_STRUCT_H
#include "elpis/geodome.h"
#include <stddef.h>
#include <stdint.h>
#define PC_STRUCT_BYTES 37984u
int pc_struct_new(const gd_index *,void **);
void pc_struct_free(void *);
int pc_struct_live(const void *);
int pc_struct_busy(const void *);
int pc_struct_rotate(void *,const uint8_t scope[32]);
int pc_struct_retire(void *);
int pc_struct_start(void *,const uint64_t[4]);
int pc_struct_stop(void *);
int pc_struct_dispatch(void *,const uint8_t *,size_t,uint8_t[200]);
int pc_struct_usage(const void *,uint64_t[4]);
int pc_struct_peek(const void *,uint32_t,uint8_t[104]);
int pc_struct_decide(void *,uint64_t,const uint8_t[32],uint32_t);
int pc_struct_reap(void *,uint64_t,const uint8_t[32]);
#endif
