#include "elpis/furyan_revision.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FUEL UINT64_C(10000000)

static unsigned long checks;

static void check(int ok,const char *name)
{
    ++checks;

    if(!ok){
        fprintf(stderr,"FAIL=%s CHECK=%lu\n",
                name,checks);
        exit(1);
    }
}

static void init(fl_problem *p,unsigned n)
{
    memset(p,0,sizeof(*p));
    p->abi=FL_ABI_VERSION;
    p->operation_count=n;
}

/*
 * Independent resource predicate for reference enumeration.
 * No production resolver propagation or matching is reused.
 */

static int compatible(
    const fl_problem *p,
    const fl_certificate *c,
    const uint16_t *mask
)
{
    unsigned i,j=0;

    for(i=0;i<p->operation_count;++i)
        if(mask[i] & (1u<<c->ranks[i]))
            return 0;

    for(i=0;i<p->edge_count;++i){
        fl_edge e=p->edges[i];
        unsigned lane;

        if(e.kind==FL_PRECEDES)
            continue;

        lane=e.kind==FL_ROUTE
            ? e.destination:e.source;

        if(mask[lane] & (1u<<c->loci[j++]))
            return 0;
    }

    for(i=0;i<p->tail_count;++i)
        if(mask[p->tails[i].lane] &
           (1u<<c->loci[j++]))
            return 0;

    return j==c->locus_count;
}

static int brute(
    const fl_problem *p,
    const uint16_t *mask,
    fl_certificate *out
)
{
    fl_certificate c={0};
    unsigned a,b,x,y,i;

    c.abi=FL_ABI_VERSION;
    c.operation_count=2;
    c.locus_count=p->tail_count;

    for(i=0;i<p->edge_count;++i)
        if(p->edges[i].kind!=FL_PRECEDES)
            ++c.locus_count;

    check(c.locus_count<=2,"reference bound");

    for(a=0;a<9;++a)
    for(b=0;b<9;++b)
    for(x=0;x<9;++x)
    for(y=0;y<9;++y){
        c.ranks[0]=(uint8_t)a;
        c.ranks[1]=(uint8_t)b;
        c.loci[0]=(uint8_t)x;
        c.loci[1]=(uint8_t)y;

        if(compatible(p,&c,mask) &&
           fl_verify(p,&c)==FL_OK){
            *out=c;
            return 1;
        }
    }

    return 0;
}

static void compare(
    const fl_problem *p,
    const uint16_t *mask
)
{
    fl_certificate expected,actual,before;
    fl_statistics stats;
    int found=brute(p,mask,&expected);
    fl_status rc;

    memset(&actual,0xa5,sizeof(actual));
    before=actual;

    rc=fl_resolve_masked(
        p,mask,FUEL,&actual,&stats
    );

    check(stats.fuel_used<=FUEL,"fuel bound");

    check(rc==(found?FL_OK:FL_UNSAT),
          "masked SAT parity");

    if(found){
        check(fl_verify(p,&actual)==FL_OK,
              "base verifier");

        check(compatible(p,&actual,mask),
              "resource verifier");

        check(memcmp(
            actual.ranks,expected.ranks,2
        )==0,"rank lexicographic parity");

        check(memcmp(
            actual.loci,expected.loci,
            actual.locus_count
        )==0,"locus lexicographic parity");
    }else{
        check(memcmp(
            &actual,&before,sizeof(actual)
        )==0,"UNSAT conservation");
    }
}

static void differential(void)
{
    fl_problem p;
    uint16_t mask[FL_MAX_OPERATIONS]={0};

    const uint16_t patterns[]={
        0,1,2,4,8,16,32,64,128,256,
        3,7,85,170,255,341,510,511
    };

    unsigned k,l,d,a,b,i,j,cases=0;

    for(k=FL_PRECEDES;k<=FL_MEMORY;++k)
    for(l=FL_ROUTE;l<=FL_MEMORY;++l)
    for(d=0;d<2;++d)
    for(a=0;a<2;++a)
    for(b=0;b<2;++b){
        init(&p,2);

        p.edge_count=1;
        p.tail_count=1;

        p.edges[0]=(fl_edge){
            (uint8_t)k,(uint8_t)d,
            (uint8_t)(1-d)
        };

        p.tails[0]=(fl_tail){
            (uint8_t)l,(uint8_t)a,(uint8_t)b
        };

        for(i=0;i<sizeof(patterns)/sizeof(patterns[0]);++i)
        for(j=0;j<sizeof(patterns)/sizeof(patterns[0]);++j){
            mask[0]=patterns[i];
            mask[1]=patterns[j];

            compare(&p,mask);
            ++cases;
        }
    }

    printf("MASKED_REFERENCE_CASES=%u\n",cases);
    puts("MASKED_SAT_UNSAT_PARITY=PASS");
    puts("MASKED_LEXICOGRAPHIC_PARITY=PASS");
}

static void fuel_and_capacity(void)
{
    fl_problem p;
    fl_certificate c,before,reference;
    fl_statistics s,old;
    uint16_t mask[FL_MAX_OPERATIONS]={0};

    uint64_t exact,budget;
    unsigned lane,i;

    init(&p,2);

    p.edge_count=1;
    p.edges[0]=(fl_edge){FL_ROUTE,0,1};

    mask[0]=1;
    mask[1]=4;

    check(fl_resolve_masked(
        &p,mask,FUEL,&reference,&s
    )==FL_OK,"alternative masked witness");

    check(reference.ranks[0]!=0,
          "occupied operation rank skipped");

    exact=s.fuel_used;

    memset(&c,0xa5,sizeof(c));
    before=c;

    for(budget=0;budget<exact;++budget){
        check(fl_resolve_masked(
            &p,mask,budget,&c,&s
        )==FL_INDETERMINATE,"SAT fuel boundary");

        check(s.fuel_used<=budget,"fuel conservation");

        check(memcmp(&c,&before,sizeof(c))==0,
              "partial witness refusal");
    }

    check(fl_resolve_masked(
        &p,mask,exact,&c,&s
    )==FL_OK,"exact SAT fuel");

    check(memcmp(&c,&reference,sizeof(c))==0,
          "exact SAT witness");

    printf("MASKED_SAT_EXACT_FUEL=%llu\n",
           (unsigned long long)exact);

    mask[0]=511;

    check(fl_resolve_masked(
        &p,mask,FUEL,&c,&s
    )==FL_UNSAT,"fully occupied lane");

    exact=s.fuel_used;
    before=c;

    for(budget=0;budget<exact;++budget){
        check(fl_resolve_masked(
            &p,mask,budget,&c,&s
        )==FL_INDETERMINATE,"UNSAT fuel boundary");

        check(s.fuel_used<=budget,"UNSAT fuel bound");

        check(memcmp(&c,&before,sizeof(c))==0,
              "incomplete proof conservation");
    }

    check(fl_resolve_masked(
        &p,mask,exact,&c,&s
    )==FL_UNSAT,"exact UNSAT fuel");

    printf("MASKED_UNSAT_EXACT_FUEL=%llu\n",
           (unsigned long long)exact);

    mask[0]=512;
    old=s;

    check(fl_resolve_masked(
        &p,mask,FUEL,&c,&s
    )==FL_INVALID,"invalid mask");

    check(memcmp(&c,&before,sizeof(c))==0,
          "invalid certificate conservation");

    check(memcmp(&s,&old,sizeof(s))==0,
          "invalid statistics conservation");

    init(&p,60);
    p.tail_count=420;

    for(lane=0;lane<60;++lane){
        mask[lane]=1;

        for(i=0;i<7;++i)
            p.tails[lane*7+i]=(fl_tail){
                FL_MEMORY,(uint8_t)lane,
                (uint8_t)lane
            };
    }

    check(fl_resolve_masked(
        &p,mask,FUEL,&c,&s
    )==FL_OK,"masked full operation capacity");

    check(compatible(&p,&c,mask),
          "full capacity resource compatibility");

    for(lane=0;lane<60;++lane)
        check(c.ranks[lane]==1,
              "full capacity rank");

    for(i=0;i<420;++i)
        check(c.loci[i]==i%7+2,
              "full capacity locus");

    printf("MASKED_CAPACITY_FUEL=%llu\n",
           (unsigned long long)s.fuel_used);

    puts("MASKED_FUEL_BOUNDARIES=PASS");
    puts("MASKED_CAPACITY=PASS");
    puts("MASKED_INVALID_INPUT_CONSERVATION=PASS");
}

static void physical(void)
{
    gd_index *g=NULL;

    fl_problem p;
    fl_port_binding b={0};
    fl_resource_snapshot snapshot={0},changed;

    fl_revision_certificate proposal,before;
    fl_statistics s;

    check(gd_create(&g)==GD_OK && g!=NULL,
          "geometry");

    init(&p,2);

    p.edge_count=1;
    p.edges[0]=(fl_edge){FL_ROUTE,0,1};

    b.abi=FL_GEOMETRY_ABI;
    b.operation_count=2;

    /* Nonidentity mapping tests physical projection. */
    b.port_index[0]=37;
    b.port_index[1]=12;

    snapshot.coordinate.owner_instance=1;
    snapshot.coordinate.committed_revision=4;
    snapshot.coordinate.resource_revision=7;
    snapshot.coordinate.geometry_generation=1;

    snapshot.unavailable[37]=1;
    snapshot.unavailable[12]=4;

    check(fl_revision_resolve(
        g,&p,&b,&snapshot,FUEL,&proposal,&s
    )==FL_OK,"physical resolution");

    check(proposal.certificate.ranks[0]==1,
          "physical operation projection");

    check(proposal.certificate.loci[0]!=2,
          "physical demand projection");

    check(fl_revision_validate(
        g,&proposal,&snapshot
    )==FL_ADMISSION_VALID,"live snapshot");

    changed=snapshot;
    ++changed.coordinate.resource_revision;

    check(fl_revision_validate(
        g,&proposal,&changed
    )==FL_ADMISSION_STALE,"resource revision");

    changed=snapshot;
    changed.unavailable[37]^=2;

    check(fl_revision_validate(
        g,&proposal,&changed
    )==FL_ADMISSION_STALE,"unversioned change");

    before=proposal;

    changed=snapshot;
    changed.unavailable[37]=511;

    check(fl_revision_resolve(
        g,&p,&b,&changed,FUEL,&proposal,&s
    )==FL_UNSAT,"physical UNSAT");

    check(memcmp(
        &proposal,&before,sizeof(proposal)
    )==0,"physical UNSAT conservation");

    check(fl_revision_resolve(
        g,&p,&b,&snapshot,0,&proposal,&s
    )==FL_INDETERMINATE,"physical fuel refusal");

    check(memcmp(
        &proposal,&before,sizeof(proposal)
    )==0,"physical fuel conservation");

    b.port_index[1]=b.port_index[0];

    check(fl_revision_resolve(
        g,&p,&b,&snapshot,FUEL,&proposal,&s
    )==FL_INVALID,"duplicate physical binding");

    check(memcmp(
        &proposal,&before,sizeof(proposal)
    )==0,"invalid binding conservation");

    gd_destroy(g);

    puts("PHYSICAL_MASK_PROJECTION=PASS");
    puts("REVISION_BOUND_MASKED_RESOLUTION=PASS");
    puts("RESOURCE_CHANGE_INVALIDATION=PASS");
    puts("REVISION_OUTPUT_CONSERVATION=PASS");
}

int main(void)
{
    differential();
    fuel_and_capacity();
    physical();

    printf("MASKED_CHECKS=%lu\n",checks);
    puts("FURYAN_MASKED_RESOLUTION=PASS");

    return 0;
}
