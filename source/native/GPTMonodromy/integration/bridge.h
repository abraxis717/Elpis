#ifndef ELPIS_M0_BRIDGE
#define ELPIS_M0_BRIDGE
#include "elpis/cognitive_transaction.h"
#include "m0.h"
typedef struct { m0_route route; double row[3]; eve_locator locator; } m0_view;
int m0_owner_read(const ct_runtime *,const eve_coordinate *,const eve_locator *,
                  const eve_key *,const m0_request *,m0_view *);
#endif
