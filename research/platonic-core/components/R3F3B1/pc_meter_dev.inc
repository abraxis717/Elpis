/* Included at end of derived native coordinator. No separate owner. */
int pc_ct_meter_configure(ct_runtime *r,const pc_meter_vector *limit){
    if(!r||!limit)return CT_INVALID;
    if(!r->ledger.open)return CT_FUEL;
    if(r->token||r->pc_work.configured)return CT_BUSY;
    return pc_meter_configure(&r->pc_work,limit)?0:CT_FUEL;
}
int pc_ct_meter_usage(const ct_runtime *r,pc_meter_vector *out){
    if(!r||!out)return CT_INVALID;
    if(!r->ledger.open||!r->pc_work.configured)return CT_FUEL;
    *out=r->pc_work.used;return 0;
}
