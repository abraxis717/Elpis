#include "hecs_publish.h"

#include <math.h>
#include <string.h>

static int valid_slot(const hecs_bank_slot *s)
{
    return s && s->storage &&
        s->capacity>0 &&
        s->capacity<=HECS_PUBLICATION_MAX_COEFFICIENTS &&
        s->identity.owner &&
        s->identity.schema &&
        s->identity.incarnation &&
        s->count<=s->capacity;
}

static int valid_normalization(
    const hecs_normalization *n)
{
    double scale=0;
    double a,b,c,d,det;
    unsigned i;

    for(i=0;i<2;i++)
        if(!isfinite(n->mean[i]))
            return 0;

    for(i=0;i<4;i++){
        double v=fabs(n->transform[i]);

        if(!isfinite(v))
            return 0;

        if(v>scale)
            scale=v;
    }

    if(scale==0)
        return 0;

    /*
     * Scale before determinant calculation
     * to avoid avoidable overflow.
     */
    a=n->transform[0]/scale;
    b=n->transform[1]/scale;
    c=n->transform[2]/scale;
    d=n->transform[3]/scale;

    det=a*d-b*c;

    return isfinite(det) && fabs(det)>1e-12;
}

static int valid_operating_limits(
    const hecs_limits *l)
{
    return isfinite(l->state_limit) &&
        l->state_limit>0 &&
        isfinite(l->action_limit) &&
        l->action_limit>0 &&
        l->max_transitions>0 &&
        l->max_transitions<=
            HECS_MAX_HORIZON*HECS_MAX_CANDIDATES;
}

hecs_pub_status hecs_slot_init(
    hecs_bank_slot *slot,
    double *storage,
    size_t capacity,
    uint64_t owner,
    uint64_t schema,
    uint64_t incarnation)
{
    hecs_bank_slot next;

    if(!slot || !storage || !capacity ||
       capacity>HECS_PUBLICATION_MAX_COEFFICIENTS ||
       !owner || !schema || !incarnation)
        return HECS_PUB_INVALID;

    memset(&next,0,sizeof(next));

    next.identity.owner=owner;
    next.identity.schema=schema;
    next.identity.incarnation=incarnation;

    next.storage=storage;
    next.capacity=capacity;

    *slot=next;

    return HECS_PUB_OK;
}

hecs_pub_status hecs_revision_check(
    const hecs_bank_slot *slot,
    const hecs_revision *expected)
{
    if(!valid_slot(slot) || !expected)
        return HECS_PUB_INVALID;

    if(expected->owner!=slot->identity.owner)
        return HECS_PUB_OWNER;

    if(expected->schema!=slot->identity.schema)
        return HECS_PUB_SCHEMA;

    if(expected->incarnation!=
            slot->identity.incarnation ||
       expected->revision!=
            slot->identity.revision)
        return HECS_PUB_STALE;

    return HECS_PUB_OK;
}

hecs_pub_status hecs_slot_publish(
    hecs_bank_slot *slot,
    const hecs_revision *expected,
    const hecs_publication *candidate,
    hecs_revision *published)
{
    hecs_pub_status rc;
    hecs_publication next;
    hecs_revision identity;

    if(!candidate || !published)
        return HECS_PUB_INVALID;

    rc=hecs_revision_check(slot,expected);

    if(rc!=HECS_PUB_OK)
        return rc;

    if(slot->identity.revision==UINT64_MAX)
        return HECS_PUB_EXHAUSTED;

    next=*candidate;

    if(hecs_validate(&next.bank)!=HECS_OK ||
       !valid_normalization(&next.normalization) ||
       !valid_operating_limits(&next.limits))
        return HECS_PUB_NUMERICAL;

    if(next.bank.count>slot->capacity)
        return HECS_PUB_CAPACITY;

    identity=slot->identity;
    identity.revision++;

    /*
     * All fallible operations precede publication.
     * memmove permits reuse of existing coefficients.
     */
    memmove(
        slot->storage,
        next.bank.coefficients,
        next.bank.count*sizeof(double)
    );

    slot->family=next.bank.family;
    slot->count=next.bank.count;
    slot->normalization=next.normalization;
    slot->limits=next.limits;
    slot->identity=identity;

    *published=identity;

    return HECS_PUB_OK;
}

hecs_pub_status hecs_slot_view(
    const hecs_bank_slot *slot,
    const hecs_revision *expected,
    hecs_publication *out)
{
    hecs_pub_status rc;
    hecs_publication result;

    if(!out)
        return HECS_PUB_INVALID;

    rc=hecs_revision_check(slot,expected);

    if(rc!=HECS_PUB_OK)
        return rc;

    if(!slot->identity.revision || !slot->count)
        return HECS_PUB_EMPTY;

    result.bank.family=slot->family;
    result.bank.coefficients=slot->storage;
    result.bank.count=slot->count;

    result.normalization=slot->normalization;
    result.limits=slot->limits;

    *out=result;

    return HECS_PUB_OK;
}
