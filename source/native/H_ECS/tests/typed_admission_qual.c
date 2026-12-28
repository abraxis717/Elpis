#include "hecs_typed_admission.h"
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;

#define CHECK(x) do { \
    ++checks; \
    if(!(x)){ \
        fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x); \
        exit(1); \
    } \
} while(0)

typedef struct {
    hecs_funnel_state *state;
    hecs_native_coordinate coordinate;
    uint64_t token;
    unsigned writes;
    unsigned fail_sample;
    unsigned fail_apply;
    unsigned reenter;
} fixture;

static int sample(
    void *p, hecs_native_coordinate *c, uint64_t *token)
{
    fixture *f=p;

    if(f->fail_sample)
        return 1;

    *c=f->coordinate;
    *token=f->token;
    return 0;
}

static int apply(void *p,const hecs_native_request *r)
{
    fixture *f=p;
    hecs_native_request nested;

    if(f->reenter){
        CHECK(hecs_native_observe(
            f->state,f,sample,HECS_NATIVE_COMMIT,0,
            &nested)==HECS_FUNNEL_INVALID);

        CHECK(hecs_native_admit(
            f->state,f,sample,apply,r
        )==HECS_FUNNEL_INVALID);
    }

    if(f->fail_apply)
        return 1;

    f->writes++;
    f->coordinate.revision++;
    f->token=0;
    return 0;
}

int main(void)
{
    hecs_funnel_state s={1,0,0};
    fixture f;
    hecs_native_request r,bad,saved;
    unsigned i;

    memset(&f,0,sizeof(f));
    f.state=&s;
    f.coordinate.session[0]=1;
    f.coordinate.instance=1;
    f.coordinate.generation=1;
    f.coordinate.state_root[0]=1;
    f.coordinate.store_instance=1;
    f.coordinate.revision=1;
    f.token=1;

    CHECK(sizeof(hecs_native_coordinate)==96);
    CHECK(offsetof(hecs_native_coordinate,instance)==32);
    CHECK(offsetof(hecs_native_coordinate,generation)==40);
    CHECK(offsetof(hecs_native_coordinate,state_root)==48);
    CHECK(offsetof(hecs_native_coordinate,store_instance)==80);
    CHECK(offsetof(hecs_native_coordinate,revision)==88);
    CHECK(sizeof(hecs_native_request)==120);

    CHECK(hecs_native_observe(
        &s,&f,sample,HECS_NATIVE_COMMIT,0,&r
    )==HECS_FUNNEL_OK);

    for(i=0;i<32;i++){
        bad=r;
        bad.coordinate.session[i]^=1;
        CHECK(hecs_native_admit(
            &s,&f,sample,apply,&bad
        )==HECS_FUNNEL_STALE);

        bad=r;
        bad.coordinate.state_root[i]^=1;
        CHECK(hecs_native_admit(
            &s,&f,sample,apply,&bad
        )==HECS_FUNNEL_STALE);
    }

#define STALE_FIELD(field) do { \
    bad=r; \
    bad.field++; \
    CHECK(hecs_native_admit( \
        &s,&f,sample,apply,&bad \
    )==HECS_FUNNEL_STALE); \
} while(0)

    STALE_FIELD(coordinate.instance);
    STALE_FIELD(coordinate.generation);
    STALE_FIELD(coordinate.store_instance);
    STALE_FIELD(coordinate.revision);
    STALE_FIELD(transaction);
    STALE_FIELD(admission_revision);

    CHECK(f.writes==0 && s.revision==1 && !s.busy);

    saved=r;
    f.fail_sample=1;

    CHECK(hecs_native_observe(
        &s,&f,sample,HECS_NATIVE_COMMIT,0,&r
    )==HECS_FUNNEL_OWNER_FAILED);

    CHECK(memcmp(&saved,&r,sizeof(r))==0);
    CHECK(!s.busy);

    f.fail_sample=0;
    f.fail_apply=1;

    CHECK(hecs_native_admit(
        &s,&f,sample,apply,&r
    )==HECS_FUNNEL_OWNER_FAILED);

    CHECK(f.writes==0 && s.revision==1 && !s.busy);

    f.fail_apply=0;
    f.reenter=1;

    CHECK(hecs_native_admit(
        &s,&f,sample,apply,&r
    )==HECS_FUNNEL_OK);

    CHECK(f.writes==1 && s.revision==2 && !s.busy);

    CHECK(hecs_native_admit(
        &s,&f,sample,apply,&r
    )==HECS_FUNNEL_STALE);

    CHECK(f.writes==1);

    CHECK(hecs_native_observe(
        &s,&f,sample,HECS_NATIVE_MODE,
        HECS_FUNNEL_CONSERVE,&r
    )==HECS_FUNNEL_OK);

    CHECK(hecs_native_admit(
        &s,&f,sample,NULL,&r
    )==HECS_FUNNEL_OK);

    CHECK(s.mode==HECS_FUNNEL_CONSERVE);
    CHECK(s.revision==3 && f.writes==1);

    s.revision=UINT64_MAX;

    CHECK(hecs_native_admit(
        &s,&f,sample,NULL,&r
    )==HECS_FUNNEL_EXHAUSTED);

    CHECK(!s.busy && f.writes==1);

    printf("COORDINATE_BYTES=%zu\n",
           sizeof(hecs_native_coordinate));
    printf("REQUEST_BYTES=%zu\n",
           sizeof(hecs_native_request));
    printf("ADMISSION_STATE_BYTES=%zu\n",sizeof(s));
    puts("FULL_LINEAGE_COMPARISON=PASS");
    puts("TRANSACTION_BINDING=PASS");
    puts("STALE_DENIAL=PASS");
    puts("FAILURE_CONSERVATION=PASS");
    puts("SYNCHRONOUS_REENTRY_DENIAL=PASS");
    puts("EXACTLY_ONCE_REPLAY=PASS");
    puts("MODE_ADMISSION=PASS");
    puts("REVISION_EXHAUSTION=PASS");
    printf("TYPED_ADMISSION_QUAL=PASS CHECKS=%u\n",checks);
    return 0;
}
