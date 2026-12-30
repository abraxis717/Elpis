#include "elpis/furyan_revision.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned long checks;

static void check(int ok,const char *name)
{
    ++checks;

    if (!ok) {
        fprintf(stderr,
            "FAIL=%s CHECK=%lu\n",name,checks);
        exit(1);
    }
}

static void fixture(
    fl_problem *p,
    fl_port_binding *b,
    fl_resource_snapshot *s
)
{
    unsigned i;

    memset(p,0,sizeof(*p));
    memset(b,0,sizeof(*b));
    memset(s,0,sizeof(*s));

    p->abi=FL_ABI_VERSION;
    p->operation_count=60u;

    p->edge_count=2u;
    p->edges[0]=(fl_edge){FL_ROUTE,0u,1u};
    p->edges[1]=(fl_edge){FL_MEMORY,1u,2u};

    p->tail_count=1u;
    p->tails[0]=(fl_tail){FL_ROUTE,2u,0u};

    b->abi=FL_GEOMETRY_ABI;
    b->operation_count=60u;

    for (i=0;i<60u;++i)
        b->port_index[i]=(uint8_t)i;

    s->coordinate=(fl_revision_coordinate){
        1u,7u,11u,1u
    };
}

static void stale(
    const gd_index *g,
    const fl_revision_certificate *proposal,
    const fl_resource_snapshot *s
)
{
    fl_resource_snapshot changed;

    changed=*s;
    ++changed.coordinate.owner_instance;

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_STALE,"owner incarnation");

    changed=*s;
    ++changed.coordinate.committed_revision;

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_STALE,"committed revision");

    changed=*s;
    ++changed.coordinate.resource_revision;

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_STALE,"resource revision");

    changed=*s;
    ++changed.coordinate.geometry_generation;

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_STALE,"geometry generation");

    changed=*s;
    changed.unavailable[59]=UINT16_C(1);

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_STALE,"unversioned occupancy");

    changed=*s;
    changed.unavailable[0]=UINT16_C(512);

    check(fl_revision_validate(g,proposal,&changed)
          ==FL_ADMISSION_INVALID,"invalid occupancy");

    puts("OWNER_INCARCATION_REFUSAL=PASS");
    puts("COMMITTED_REVISION_REFUSAL=PASS");
    puts("RESOURCE_REVISION_REFUSAL=PASS");
    puts("GEOMETRY_GENERATION_REFUSAL=PASS");
    puts("UNVERSIONED_RESOURCE_CHANGE_REFUSAL=PASS");
}

static void occupancy(
    const gd_index *g,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_certificate *c,
    const fl_resource_snapshot *s
)
{
    fl_revision_certificate out;
    fl_revision_certificate before;

    unsigned port,rank;
    unsigned conflicts=0;
    unsigned accepted=0;

    /*
     * Independent occupancy oracle for this fixture.
     *
     * The two relational demands share lane 1.
     * The tail occupies lane 2.
     *
     * The fixture has no precedes edges.
     */
    uint16_t expected[60]={0};

    for (port=0;port<60u;++port)
        expected[port]=(uint16_t)(
            UINT16_C(1)<<c->ranks[port]
        );


    expected[1] |= (uint16_t)(
        UINT16_C(1)<<c->loci[0]
    );

    expected[1] |= (uint16_t)(
        UINT16_C(1)<<c->loci[1]
    );

    expected[2] |= (uint16_t)(
        UINT16_C(1)<<c->loci[2]
    );


    for (port=0;port<60u;++port) {
        for (rank=0;rank<9u;++rank) {
            fl_resource_snapshot changed=*s;
            fl_admission_status status;
            uint16_t bit=(uint16_t)(
                UINT16_C(1)<<rank
            );

            changed.unavailable[port]=bit;

            memset(&out,0xA5,sizeof(out));
            memcpy(&before,&out,sizeof(out));

            status=fl_revision_prepare(
                g,p,b,c,&changed,&out
            );

            if ((expected[port]&bit)!=0u) {
                check(status==FL_ADMISSION_CONFLICT,
                      "occupied physical locus");

                check(memcmp(&out,&before,sizeof(out))==0,
                      "conflict output conservation");

                ++conflicts;
            } else {
                check(status==FL_ADMISSION_VALID,
                      "unoccupied physical locus");

                check(fl_revision_validate(
                          g,&out,&changed)
                      ==FL_ADMISSION_VALID,
                      "accepted proposal");

                ++accepted;
            }
        }
    }

    check(conflicts==63u,"operation and demand count");
    check(accepted==477u,"free physical locus count");

    printf("PHYSICAL_LOCUS_CASES=%u\n",
           conflicts+accepted);

    printf("OCCUPIED_LOCUS_REFUSALS=%u\n",conflicts);
    printf("UNOCCUPIED_LOCUS_ACCEPTANCES=%u\n",accepted);

    puts("ALL_540_LOCUS_OCCUPANCY_CASES=PASS");
}

static void symmetry(
    const gd_index *g,
    const gm_a5_action *a,
    const fl_problem *p,
    const fl_port_binding *b,
    const fl_certificate *c,
    const fl_resource_snapshot *s
)
{
    unsigned r,port,rank;
    unsigned cases=0;

    for (r=0;r<GM_A5_ORDER;++r) {
        fl_port_binding rotated;
        uint32_t inverse;

        check(fl_rotate_binding(
                  g,a,p,b,r,&rotated)==FL_OK,
              "rotate binding");

        check(gm_a5_inverse(a,r,&inverse)==GM_OK,
              "inverse rotation");

        for (port=0;port<60u;++port) {
            for (rank=0;rank<9u;++rank) {
                fl_resource_snapshot original=*s;
                fl_resource_snapshot transformed;
                fl_resource_snapshot recovered;

                fl_revision_certificate first;
                fl_revision_certificate second;

                fl_admission_status x,y;

                original.unavailable[port]=(uint16_t)(
                    UINT16_C(1)<<rank
                );

                check(fl_rotate_snapshot(
                          a,&original,r,&transformed)
                      ==FL_ADMISSION_VALID,
                      "rotate resources");

                check(fl_rotate_snapshot(
                          a,&transformed,inverse,
                          &recovered)
                      ==FL_ADMISSION_VALID,
                      "inverse resources");

                check(memcmp(
                          original.unavailable,
                          recovered.unavailable,
                          sizeof(original.unavailable))==0,
                      "resource roundtrip");

                x=fl_revision_prepare(
                    g,p,b,c,&original,&first
                );

                y=fl_revision_prepare(
                    g,p,&rotated,c,&transformed,&second
                );

                check(x==y,"resource state equivariance");

                check(x==FL_ADMISSION_VALID ||
                      x==FL_ADMISSION_CONFLICT,
                      "expected admission outcome");

                ++cases;
            }
        }
    }

    printf("RESOURCE_EQUIVARIANCE_CASES=%u\n",cases);
    puts("RESOURCE_ROTATION_INVERSE=PASS");
    puts("RESOURCE_STATE_EQUIVARIANCE=PASS");
}

int main(void)
{
    gd_index *g=NULL;
    gm_a5_action action;

    fl_problem p;
    fl_port_binding b;
    fl_resource_snapshot s;

    fl_certificate c;
    fl_statistics stats;

    fl_revision_certificate proposal;
    fl_revision_certificate before;

    check(gd_create(&g)==GD_OK && g!=NULL,
          "geometry");

    check(gm_a5_build(g,&action)==GM_OK,
          "group action");

    fixture(&p,&b,&s);

    check(fl_resolve(
              &p,UINT64_C(1000000),&c,&stats)==FL_OK,
          "certificate resolution");

    check(fl_revision_prepare(
              g,&p,&b,&c,&s,&proposal)
          ==FL_ADMISSION_VALID,
          "prepare proposal");

    check(fl_revision_validate(g,&proposal,&s)
          ==FL_ADMISSION_VALID,
          "current proposal");

    memcpy(&before,&proposal,sizeof(proposal));

    stale(g,&proposal,&s);
    occupancy(g,&p,&b,&c,&s);
    symmetry(g,&action,&p,&b,&c,&s);

    check(memcmp(
              &proposal,&before,sizeof(proposal))==0,
          "proposal conservation");

    proposal.certificate.ranks[1]=
        proposal.certificate.ranks[0];

    check(fl_revision_validate(g,&proposal,&s)
          ==FL_ADMISSION_BAD_WITNESS,
          "tampered witness");

    puts("TAMPERED_WITNESS_REFUSAL=PASS");
    puts("PROPOSAL_CONSERVATION=PASS");

    printf("REVISION_COORDINATE_BYTES=%zu\n",
           sizeof(fl_revision_coordinate));

    printf("RESOURCE_SNAPSHOT_BYTES=%zu\n",
           sizeof(fl_resource_snapshot));

    printf("REVISION_CERTIFICATE_BYTES=%zu\n",
           sizeof(fl_revision_certificate));

    gd_destroy(g);

    printf("REVISION_CHECKS=%lu\n",checks);
    puts("FURYAN_REVISION_CERTIFICATE=PASS");

    return 0;
}
