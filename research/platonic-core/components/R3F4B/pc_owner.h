#ifndef PC_OWNER_H
#define PC_OWNER_H
#include "elpis/cognitive_transaction.h"
typedef struct {double initial[120],x[160],y[96],slow[120],fast[120];uint8_t provenance[32];} pc_owner_sample;
_Static_assert(sizeof(pc_owner_sample)==4960,"owner fixture ABI");
int pc_owner_adapt_bound(ct_runtime *,uint64_t,uint32_t,const eve_key *,const uint8_t [32],const double *,const double *,const void *);
int pc_owner_invoke(ct_runtime *,const gd_index *,uint64_t,uint32_t,const eve_key *,const uint8_t [32],const double *,const double *);
int pc_owner_data(const gd_index *,uint32_t,uint32_t,uint32_t,pc_owner_sample *);
int pc_owner_prepare(ct_runtime *,uint32_t,uint32_t,uint32_t,pc_owner_sample *);
#endif
