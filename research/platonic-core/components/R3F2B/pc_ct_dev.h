/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PC_CT_DEV_H
#define PC_CT_DEV_H
#include "elpis/cognitive_transaction.h"
/* Private DEV seam. Fixed linked adapter, not an externally supplied callback.
 * ctx is trusted test configuration, never a model input. */
int pc_ct_adapt(ct_runtime *,uint64_t,uint32_t,const eve_key *,const uint8_t[32],const double *,const double *,const void *ctx);
int pc_f2b_episode(cgp_pool *,const cgp_handle *,const gd_index *,uint32_t,uint64_t,uint64_t,const double *,const double *,const uint8_t[32],const void *);
#endif
