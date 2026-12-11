/* SPDX-License-Identifier: Apache-2.0 */
#ifndef PC_POOL_DEV_H
#define PC_POOL_DEV_H
#include "elpis/cgc_pool.h"
/* DEV-only trusted, serialized, nonaliasing caller. No authorization.
 * Numerical/structural admission is the controller's responsibility. */
cgr_status pc_pool_replace_pending(cgp_pool *, const cgp_handle *, uint64_t revision,
 uint64_t observation, unsigned step, const double raw[CGR_PARAMS], const double replacement[CGR_PARAMS]);
/* Test-only byte snapshot, no pointer into pool escapes. Never persist image. */
cgr_status pc_pool_test_image(const cgp_pool *, unsigned char *, size_t);
#endif
