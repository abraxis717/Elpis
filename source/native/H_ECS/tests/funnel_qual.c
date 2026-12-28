#include "hecs_funnel.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>

static unsigned checks;
#define CHECK(x) do { checks++; if(!(x)){ \
  fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x); return 1; \
} } while(0)

typedef struct {
    hecs_bank_slot slot;
    double storage[40];
    hecs_funnel_envelope envelope;
    double applied_action;
    unsigned writes;
    unsigned reject_write;
    hecs_funnel_state *state;
    unsigned reenter_rejected;
    unsigned sample_calls;
    unsigned reject_sample;
    unsigned sample_reentry;
    unsigned sample_observe_denied;
    unsigned sample_admit_denied;
    unsigned nested_output_conserved;
    unsigned apply_admit_denied;
    unsigned apply_output_conserved;
} fixture;

static int sample(void *p, hecs_funnel_envelope *out)
{
    fixture *f=(fixture *)p;
    f->sample_calls++;

    if(f->sample_reentry && f->state){
        hecs_funnel_envelope scratch, saved;
        hecs_funnel_request nested;
        hecs_funnel_state result, prior;

        memset(&scratch,0xa5,sizeof(scratch));
        memcpy(&saved,&scratch,sizeof(saved));

        memset(&nested,0,sizeof(nested));
        nested.kind=HECS_FUNNEL_MODE_REQUEST;
        nested.mode=HECS_FUNNEL_CONSERVE;

        memset(&result,0x5a,sizeof(result));
        memcpy(&prior,&result,sizeof(prior));

        /* Prevent infinite recursion if the guard is defective. */
        f->sample_reentry=0;

        if(hecs_funnel_observe(
            f->state,&f->slot,f,sample,&scratch
        )==HECS_FUNNEL_INVALID)
            f->sample_observe_denied++;

        if(hecs_funnel_admit(
            f->state,&f->slot,f,sample,NULL,&nested,&result
        )==HECS_FUNNEL_INVALID)
            f->sample_admit_denied++;

        if(memcmp(&scratch,&saved,sizeof(saved))==0 &&
           memcmp(&result,&prior,sizeof(prior))==0)
            f->nested_output_conserved++;
    }

    *out=f->envelope;
    out->key.bank=f->slot.identity;

    return f->reject_sample ? 1 : 0;
}

static int apply(void *p,double action)
{
    fixture *f=(fixture *)p;
    if(f->reject_write)return 1;
    if(f->state){
        hecs_funnel_envelope scratch;
        if(hecs_funnel_observe(f->state,&f->slot,f,sample,&scratch)==HECS_FUNNEL_INVALID)
            f->reenter_rejected++;

        {
            hecs_funnel_request nested;
            hecs_funnel_state result,prior;

            memset(&nested,0,sizeof(nested));
            nested.kind=HECS_FUNNEL_MODE_REQUEST;
            nested.mode=HECS_FUNNEL_CONSERVE;

            memset(&result,0x5a,sizeof(result));
            memcpy(&prior,&result,sizeof(prior));

            if(hecs_funnel_admit(
                f->state,&f->slot,f,sample,NULL,&nested,&result
            )==HECS_FUNNEL_INVALID)
                f->apply_admit_denied++;

            if(memcmp(&result,&prior,sizeof(prior))==0)
                f->apply_output_conserved++;
        }
    }
    f->writes++;
    f->applied_action=action;
    f->envelope.harness++;
    return 0;
}

static int setup(fixture *f, hecs_funnel_state *state)
{
    double init[8]={0.,1.,0.,1.,0.,0.,1.,1.};
    hecs_publication pub;
    hecs_revision expected,published;
    memset(f,0,sizeof(*f));
    memset(&pub,0,sizeof(pub));
    if(hecs_slot_init(&f->slot,f->storage,40,1,2,3)!=HECS_PUB_OK)
        return 0;
    pub.bank.family=HECS_AFFINE;
    pub.bank.coefficients=init;
    pub.bank.count=8;
    pub.normalization.transform[0]=1.;
    pub.normalization.transform[3]=1.;
    pub.limits.state_limit=4.;
    pub.limits.action_limit=1.;
    pub.limits.max_transitions=256;
    expected=f->slot.identity;
    if(hecs_slot_publish(&f->slot,&expected,&pub,&published)!=HECS_PUB_OK)
        return 0;
    f->envelope.key.bank=published;
    f->envelope.key.observation=100;
    f->envelope.key.objective=200;
    f->envelope.coefficients=300;
    f->envelope.harness=400;
    hecs_funnel_init(state);
    return 1;
}


static int same_state(
    const hecs_funnel_state *a,
    const hecs_funnel_state *b)
{
    return a->revision==b->revision &&
           a->mode==b->mode &&
           a->busy==b->busy;
}

static int adversarial(void)
{
    fixture f;
    hecs_funnel_state state,out,before,output_before;
    hecs_funnel_envelope snap,env_before;
    hecs_funnel_request req;
    hecs_proposal proposal;
    hecs_publication pub;
    hecs_revision bank_before;
    double storage_before[40];
    unsigned i,calls;
    unsigned start=checks;

    const double invalid_actions[]={
        NAN,INFINITY,-INFINITY,1.00001,-1.00001
    };

    const double invalid_limits[]={
        NAN,INFINITY,-INFINITY,-1.0
    };

    /* Observation callback: nested observation and admission. */
    CHECK(setup(&f,&state));

    f.state=&state;
    f.sample_reentry=1;

    before=state;

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    CHECK(f.sample_observe_denied==1);
    CHECK(f.sample_admit_denied==1);
    CHECK(f.nested_output_conserved==1);
    CHECK(f.sample_calls==1);
    CHECK(same_state(&state,&before));
    CHECK(f.writes==0);

    /* Admission callback: nested observation and admission. */
    memset(&req,0,sizeof(req));
    req.kind=HECS_FUNNEL_MODE_REQUEST;
    req.mode=HECS_FUNNEL_REFINE;
    req.observed=snap;

    f.sample_reentry=1;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_OK);

    CHECK(f.sample_observe_denied==2);
    CHECK(f.sample_admit_denied==2);
    CHECK(f.nested_output_conserved==2);
    CHECK(f.sample_calls==2);
    CHECK(state.revision==2);
    CHECK(state.mode==HECS_FUNNEL_REFINE);
    CHECK(state.busy==0);
    CHECK(f.writes==0);
    CHECK(same_state(&state,&out));

    /* Replay cannot execute a second mode transition. */
    before=state;
    memset(&out,0x5a,sizeof(out));
    memcpy(&output_before,&out,sizeof(out));

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_STALE);

    CHECK(same_state(&state,&before));
    CHECK(memcmp(&out,&output_before,sizeof(out))==0);

    /* A failing sample writes only to internal scratch. */
    CHECK(setup(&f,&state));

    f.reject_sample=1;
    before=state;

    memset(&snap,0xa5,sizeof(snap));
    memcpy(&env_before,&snap,sizeof(snap));

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OWNER_FAILED);

    CHECK(memcmp(&snap,&env_before,sizeof(snap))==0);
    CHECK(same_state(&state,&before));

    f.reject_sample=0;

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    req.observed=snap;
    f.reject_sample=1;

    memset(&out,0x5a,sizeof(out));
    memcpy(&output_before,&out,sizeof(out));

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_OWNER_FAILED);

    CHECK(same_state(&state,&before));
    CHECK(memcmp(&out,&output_before,sizeof(out))==0);
    CHECK(f.writes==0);

    f.reject_sample=0;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_OK);

    CHECK(state.revision==2);
    CHECK(state.busy==0);

    /* Nonfinite and out-of-envelope action rejection. */
    CHECK(setup(&f,&state));

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    memset(&proposal,0,sizeof(proposal));

    proposal.key=snap.key;
    proposal.status=HECS_OK;
    proposal.result.selected=0;
    proposal.result.cost=1.0;

    req.kind=HECS_FUNNEL_ACTION_REQUEST;
    req.observed=snap;
    req.proposal=&proposal;

    before=state;

    for(i=0;i<sizeof(invalid_actions)/sizeof(invalid_actions[0]);i++){
        proposal.result.action=invalid_actions[i];

        memset(&out,0x5a,sizeof(out));
        memcpy(&output_before,&out,sizeof(out));

        CHECK(hecs_funnel_admit(
            &state,&f.slot,&f,sample,apply,&req,&out
        )==HECS_FUNNEL_REJECTED);

        CHECK(same_state(&state,&before));
        CHECK(memcmp(&out,&output_before,sizeof(out))==0);
        CHECK(f.writes==0);
    }

    proposal.result.action=.25;

    for(i=0;i<sizeof(invalid_limits)/sizeof(invalid_limits[0]);i++){
        f.slot.limits.action_limit=invalid_limits[i];

        memset(&out,0x5a,sizeof(out));
        memcpy(&output_before,&out,sizeof(out));

        CHECK(hecs_funnel_admit(
            &state,&f.slot,&f,sample,apply,&req,&out
        )==HECS_FUNNEL_REJECTED);

        CHECK(same_state(&state,&before));
        CHECK(memcmp(&out,&output_before,sizeof(out))==0);
        CHECK(f.writes==0);
    }

    f.slot.limits.action_limit=1.0;

    /* Invalid candidate selection. */
    proposal.result.selected=HECS_MAX_CANDIDATES;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,apply,&req,&out
    )==HECS_FUNNEL_REJECTED);

    CHECK(same_state(&state,&before));
    CHECK(f.writes==0);

    proposal.result.selected=0;

    /* Apply failure must preserve state and output. */
    f.reject_write=1;

    memset(&out,0x5a,sizeof(out));
    memcpy(&output_before,&out,sizeof(out));

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,apply,&req,&out
    )==HECS_FUNNEL_OWNER_FAILED);

    CHECK(same_state(&state,&before));
    CHECK(memcmp(&out,&output_before,sizeof(out))==0);
    CHECK(f.writes==0);
    CHECK(f.envelope.harness==400);

    /* Recovery and nested admission during the actual write. */
    f.reject_write=0;
    f.state=&state;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,apply,&req,&out
    )==HECS_FUNNEL_OK);

    CHECK(f.reenter_rejected==1);
    CHECK(f.apply_admit_denied==1);
    CHECK(f.apply_output_conserved==1);
    CHECK(f.writes==1);
    CHECK(f.applied_action==.25);
    CHECK(f.envelope.harness==401);
    CHECK(state.revision==2);
    CHECK(state.busy==0);

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,apply,&req,&out
    )==HECS_FUNNEL_STALE);

    CHECK(f.writes==1);

    /* Failed bank publication must not mutate the bank. */
    CHECK(setup(&f,&state));

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    CHECK(hecs_slot_view(
        &f.slot,&snap.key.bank,&pub
    )==HECS_PUB_OK);

    req.kind=HECS_FUNNEL_BANK_REQUEST;
    req.observed=snap;
    req.bank=&pub;

    bank_before=f.slot.identity;
    memcpy(storage_before,f.storage,sizeof(storage_before));
    before=state;

    pub.limits.action_limit=NAN;

    memset(&out,0x5a,sizeof(out));
    memcpy(&output_before,&out,sizeof(out));

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_REJECTED);

    CHECK(same_state(&state,&before));
    CHECK(memcmp(&out,&output_before,sizeof(out))==0);
    CHECK(f.slot.identity.revision==bank_before.revision);
    CHECK(memcmp(storage_before,f.storage,sizeof(storage_before))==0);

    pub.limits.action_limit=1.0;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_OK);

    CHECK(state.revision==2);
    CHECK(state.busy==0);
    CHECK(f.slot.identity.revision==bank_before.revision+1);

    /* Exhaustion: final valid increment, then permanent refusal. */
    CHECK(setup(&f,&state));

    state.revision=UINT64_MAX-1;

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    req.kind=HECS_FUNNEL_MODE_REQUEST;
    req.mode=HECS_FUNNEL_CONSERVE;
    req.observed=snap;

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_OK);

    CHECK(state.revision==UINT64_MAX);
    CHECK(state.busy==0);

    CHECK(hecs_funnel_observe(
        &state,&f.slot,&f,sample,&snap
    )==HECS_FUNNEL_OK);

    req.observed=snap;
    req.mode=HECS_FUNNEL_REFINE;

    before=state;
    calls=f.sample_calls;

    memset(&out,0x5a,sizeof(out));
    memcpy(&output_before,&out,sizeof(out));

    CHECK(hecs_funnel_admit(
        &state,&f.slot,&f,sample,NULL,&req,&out
    )==HECS_FUNNEL_EXHAUSTED);

    CHECK(same_state(&state,&before));
    CHECK(memcmp(&out,&output_before,sizeof(out))==0);
    CHECK(f.sample_calls==calls);
    CHECK(f.writes==0);

    printf("ADVERSARIAL_CHECKS=%u\n",checks-start);
    printf("SAMPLE_REENTRY_DENIAL=PASS\n");
    printf("APPLY_REENTRY_DENIAL=PASS\n");
    printf("NONFINITE_DENIAL=PASS\n");
    printf("FAILURE_CONSERVATION=PASS\n");
    printf("FAILURE_RECOVERY=PASS\n");
    printf("BANK_REJECTION_CONSERVATION=PASS\n");
    printf("EXACTLY_ONCE_REPLAY=PASS\n");
    printf("REVISION_EXHAUSTION=PASS\n");

    return 0;
}

int main(void)
{
    fixture f;
    hecs_funnel_state state,out,before;
    hecs_funnel_envelope snap;
    hecs_funnel_request req;
    hecs_proposal proposal;
    hecs_publication pub;
    hecs_revision saved,now;
    unsigned i;

    CHECK(setup(&f,&state));
    CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
    memset(&req,0,sizeof(req));
    req.kind=HECS_FUNNEL_MODE_REQUEST;
    req.observed=snap;
    req.mode=HECS_FUNNEL_REFINE;
    before=state;
    for(i=0;i<5;i++){
        /* CGC coefficients, observation, objective, owner epoch, bank. */
        CHECK(setup(&f,&state));
        CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
        req.observed=snap;
        if(i==0)f.envelope.coefficients++;
        if(i==1)f.envelope.key.observation++;
        if(i==2)f.envelope.key.objective++;
        if(i==3)f.envelope.harness++;
        if(i==4)f.slot.identity.revision++;
        before=state;
        out.revision=UINT64_MAX;
        CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,NULL,&req,&out)==HECS_FUNNEL_STALE);
        CHECK(state.revision==before.revision && state.mode==before.mode);
        CHECK(out.revision==UINT64_MAX);
        CHECK(f.writes==0);
    }
    CHECK(setup(&f,&state));
    CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
    req.observed=snap;
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,NULL,&req,&out)==HECS_FUNNEL_OK);
    CHECK(state.mode==HECS_FUNNEL_REFINE && state.revision==2);
    CHECK(f.writes==0);
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,NULL,&req,&out)==HECS_FUNNEL_STALE);

    CHECK(setup(&f,&state));
    CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
    memset(&proposal,0,sizeof(proposal));
    proposal.key=snap.key;
    proposal.status=HECS_OK;
    proposal.result.selected=0;
    proposal.result.action=.25;
    proposal.result.cost=1.;
    req.kind=HECS_FUNNEL_ACTION_REQUEST;
    req.observed=snap;
    req.proposal=&proposal;
    f.state=&state;
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,apply,&req,&out)==HECS_FUNNEL_OK);
    CHECK(f.reenter_rejected==1);
    CHECK(f.writes==1 && f.applied_action==.25);
    CHECK(state.busy==0);
    CHECK(state.revision==2 && f.envelope.harness==401);
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,apply,&req,&out)==HECS_FUNNEL_STALE);
    CHECK(f.writes==1);

    CHECK(setup(&f,&state));
    CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
    req.observed=snap;
    proposal.key=snap.key;
    f.reject_write=1;
    before=state;
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,apply,&req,&out)==HECS_FUNNEL_OWNER_FAILED);
    CHECK(f.writes==0 && state.revision==before.revision);

    CHECK(setup(&f,&state));
    CHECK(hecs_funnel_observe(&state,&f.slot,&f,sample,&snap)==HECS_FUNNEL_OK);
    req.kind=HECS_FUNNEL_BANK_REQUEST;
    req.observed=snap;
    req.bank=&pub;
    CHECK(hecs_slot_view(&f.slot,&snap.key.bank,&pub)==HECS_PUB_OK);
    saved=f.slot.identity;
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,NULL,&req,&out)==HECS_FUNNEL_OK);
    now=f.slot.identity;
    CHECK(now.revision==saved.revision+1);
    CHECK(hecs_funnel_admit(&state,&f.slot,&f,sample,NULL,&req,&out)==HECS_FUNNEL_STALE);

    CHECK(adversarial()==0);
    printf("FUNNEL_QUAL=PASS CHECKS=%u\n",checks);
    return 0;
}
