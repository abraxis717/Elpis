#include "harp_ingress_exec.h"

static int direct_inspect(
    void *context,gdc_stats *out)
{
    return gdc_inspect(context,out)==GDC_OK
        ? HR_OK : HR_OWNER;
}

static int direct_read(
    void *context,uint32_t address,
    void *out,size_t length)
{
    gdc_mapping mapping;

    if(gdc_resolve_mapping(
        context,address,&mapping)!=GDC_OK)
        return HR_OWNER;

    return gdc_owned_copy(
        context,&mapping,out,length)==GDC_OK
        ? HR_OK : HR_OWNER;
}

static int direct_apply(
    void *context,
    const gdc_owned_change *changes,
    size_t count,uint64_t revision,
    size_t peak_extra_limit)
{
    return gdc_owned_apply(
        context,changes,count,revision,
        peak_extra_limit)==GDC_OK
        ? HR_OK : HR_OWNER;
}

int hi_append(
    gdc_directory *d,
    ha_view *v,
    const ha_ticket *ticket,
    const uint16_t *tokens,
    size_t count,
    size_t peak_extra_limit,
    hi_metrics *metrics)
{
    const hi_execution execution={
        d,direct_inspect,direct_read,direct_apply
    };

    return hi_append_exec(
        &execution,v,ticket,tokens,count,
        peak_extra_limit,metrics);
}
