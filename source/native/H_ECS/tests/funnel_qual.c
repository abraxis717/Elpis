#include "hecs_funnel.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>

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
} fixture;

static int sample(void *p, hecs_funnel_envelope *out)
{
    fixture *f=(fixture *)p;
    *out=f->envelope;
    out->key.bank=f->slot.identity;
    return 0;
}

static int apply(void *p,double action)
{
    fixture *f=(fixture *)p;
    if(f->reject_write)return 1;
    if(f->state){
        hecs_funnel_envelope scratch;
        if(hecs_funnel_observe(f->state,&f->slot,f,sample,&scratch)==HECS_FUNNEL_INVALID)
            f->reenter_rejected++;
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

    printf("FUNNEL_QUAL=PASS CHECKS=%u\n",checks);
    return 0;
}
