#ifndef ELPIS_EXPERIMENT_M0
#define ELPIS_EXPERIMENT_M0
#include "elpis/geodome.h"
enum { M0_ABI=1, M0_CAP=512, M0_I=1, M0_G=2, M0_M=3 };
typedef struct {
    uint32_t abi, profile, code, sheet, length;
    const uint32_t *arcs;
} m0_request;
typedef struct { uint32_t code, vertex, sheet, op; } m0_route;
/* The trusted caller supplies length readable arc IDs. No partial outputs. */
int m0_resolve(const gd_index *,const m0_request *,m0_route *);
int m0_then(unsigned,unsigned,unsigned *);
int m0_inverse(unsigned,unsigned *);
int m0_apply(unsigned,unsigned,unsigned *);
int m0_label(const gd_index *,unsigned,uint32_t,unsigned *);
#endif
