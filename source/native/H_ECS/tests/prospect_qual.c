#include "hecs_prospect.h"

#define main controlled_reference_main
#include "controlled_reference.c"
#undef main

#define Q_SEEDS 8
#define Q_REQUESTS 128
#define Q_H 16
#define Q_K 16
#define Q_B 4
#define Q_BLOCKS 4

static const double alphabet[5]={
    -1.,-.5,0.,.5,1.
};

static uint64_t requests;
static uint64_t accepted;
static uint64_t abstained;
static uint64_t stale_checks;
static uint64_t envelope_checks;
static uint64_t forecast_checks;
static uint64_t conservation_checks;

static void result_equal(
    const hecs_result *a,
    const hecs_result *b)
{
    require(
        a->transitions==b->transitions,
        "transitions");

    require(
        a->evaluated==b->evaluated,
        "evaluated");

    require(
        a->refused==b->refused,
        "refused");

    require(
        a->selected==b->selected,
        "selected");

    if(a->selected!=UINT32_MAX){
        require(
            a->action==b->action,
            "action");

        require(
            a->cost==b->cost,
            "cost");

        require(
            a->terminal.x[0]==
                b->terminal.x[0] &&
            a->terminal.x[1]==
                b->terminal.x[1],
            "terminal");
    }
}

static void exercise(
    unsigned world,
    unsigned seed,
    hecs_family family)
{
    model m={0};

    double storage[40];

    hecs_bank_slot slot;
    hecs_revision revision;

    hecs_publication publication;

    unsigned i,j,b,t;

    fit(&m,world,seed,family);

    memset(&slot,0,sizeof(slot));
    memset(&publication,0,sizeof(publication));

    require(
        hecs_slot_init(
            &slot,storage,40,
            1+world,
            (uint64_t)family,
            1+seed
        )==HECS_OK,
        "slot_init");

    publication.bank.family=family;
    publication.bank.coefficients=m.c;
    publication.bank.count=m.count;

    publication.normalization.mean[0]=0.;
    publication.normalization.mean[1]=0.;

    publication.normalization.transform[0]=1.;
    publication.normalization.transform[1]=0.;
    publication.normalization.transform[2]=0.;
    publication.normalization.transform[3]=1.;

    publication.limits.state_limit=4.;
    publication.limits.action_limit=1.;
    publication.limits.max_transitions=
        Q_H*Q_K;

    revision=slot.identity;

    require(
        hecs_slot_publish(
            &slot,&revision,
            &publication,&revision
        )==HECS_OK,
        "initial_publication");

    rng_state=
        UINT64_C(271800001)+
        (uint64_t)world*1000033+
        (uint64_t)seed*7919;

    for(i=0;i<Q_REQUESTS;i++){
        hecs_prospect_request request;

        hecs_proposal dense_out,compact_out;
        hecs_proposal guard,snapshot;

        hecs_result direct_dense,direct_compact;

        hecs_forecast_result forecast_out;

        hecs_state direct_forecast;

        hecs_publication view;

        hecs_bank_slot slot_before;

        double storage_before[40];

        double actions[Q_H*Q_K];
        uint8_t indices[Q_K*Q_BLOCKS];

        hecs_plan dense={
            Q_H,Q_K,
            actions,Q_H*Q_K
        };

        hecs_compact_plan compact={
            Q_H,Q_K,Q_B,
            alphabet,5,
            indices,Q_K*Q_BLOCKS
        };

        hecs_status sd,sc,rd,rc;

        memset(&request,0,sizeof(request));

        request.key.bank=revision;
        request.key.observation=i+1;
        request.key.objective=i+1;

        request.initial.x[0]=symmetric();
        request.initial.x[1]=symmetric();

        request.objective.target.x[0]=
            symmetric();

        request.objective.target.x[1]=
            symmetric();

        request.objective.state_weight[0]=1.;
        request.objective.state_weight[1]=.5;
        request.objective.action_weight=.02;
        request.objective.terminal_weight=.25;

        request.limits=publication.limits;

        for(j=0;j<Q_K;j++){
            for(b=0;b<Q_BLOCKS;b++){
                unsigned k=
                    (unsigned)(next_u64()%5);

                indices[j*Q_BLOCKS+b]=
                    (uint8_t)k;

                for(t=0;t<Q_B;t++)
                    actions[
                        j*Q_H+b*Q_B+t
                    ]=alphabet[k];
            }
        }

        /*
         * Guaranteed abstention requests.
         */

        if(i%32==0){
            request.limits.action_limit=.1;

            for(j=0;j<Q_K*Q_BLOCKS;j++)
                indices[j]=4;

            for(j=0;j<Q_K*Q_H;j++)
                actions[j]=1.;
        }

        require(
            hecs_slot_view(
                &slot,&revision,&view
            )==HECS_OK,
            "published_view");

        memcpy(
            &slot_before,&slot,
            sizeof(slot));

        memcpy(
            storage_before,storage,
            m.count*sizeof(double));

        rd=hecs_evaluate(
            &view.bank,
            &request.initial,
            &request.objective,
            &request.limits,
            &dense,&direct_dense);

        rc=hecs_evaluate_compact(
            &view.bank,
            &request.initial,
            &request.objective,
            &request.limits,
            &compact,&direct_compact);

        sd=hecs_prospect_dense(
            &slot,&request,
            &dense,&dense_out);

        sc=hecs_prospect_compact(
            &slot,&request,
            &compact,&compact_out);

        require(
            rd==rc && rd==sd && sd==sc,
            "bound_direct_status");

        require(
            sd==HECS_OK ||
            sd==HECS_ABSTAIN,
            "request_status");

        require(
            dense_out.status==sd &&
            compact_out.status==sc,
            "proposal_status");

        result_equal(
            &dense_out.result,
            &direct_dense);

        result_equal(
            &compact_out.result,
            &direct_compact);

        result_equal(
            &dense_out.result,
            &compact_out.result);

        require(
            hecs_proposal_check(
                &slot,&request.key,
                &dense_out
            )==sd,
            "dense_freshness");

        require(
            hecs_proposal_check(
                &slot,&request.key,
                &compact_out
            )==sc,
            "compact_freshness");

        requests++;

        if(sd==HECS_OK)
            accepted++;
        else
            abstained++;

        /*
         * Forecast parity under the same
         * revision and publication envelope.
         */

        require(
            hecs_predict(
                &view.bank,
                &request.initial,
                0.,
                &request.limits,
                &direct_forecast
            )==HECS_OK,
            "direct_forecast");

        require(
            hecs_prospect_forecast(
                &slot,&revision,
                request.key.observation,
                &request.initial,
                0.,
                &request.limits,
                &forecast_out
            )==HECS_OK,
            "bound_forecast");

        require(
            forecast_out.state.x[0]==
                direct_forecast.x[0] &&
            forecast_out.state.x[1]==
                direct_forecast.x[1],
            "forecast_parity");

        require(
            forecast_out.observation==
                request.key.observation,
            "forecast_observation");

        forecast_checks++;

        /*
         * Observation and objective changes
         * independently invalidate proposals.
         */

        {
            hecs_prospect_key current=
                request.key;

            current.observation++;

            require(
                hecs_proposal_check(
                    &slot,&current,
                    &compact_out
                )!=HECS_OK,
                "stale_observation");

            current=request.key;
            current.objective++;

            require(
                hecs_proposal_check(
                    &slot,&current,
                    &compact_out
                )!=HECS_OK,
                "stale_objective");

            stale_checks+=2;
        }

        /*
         * Request-local limits may never
         * expand the publication envelope.
         */

        for(j=0;j<4;j++){
            hecs_prospect_request invalid=
                request;

            if(j==0)
                invalid.limits.state_limit=5.;

            if(j==1)
                invalid.limits.action_limit=2.;

            if(j==2)
                invalid.limits.max_transitions=
                    Q_H*Q_K+1;

            if(j==3)
                invalid.limits.max_transitions=
                    Q_H*Q_K-1;

            memset(&guard,0xA5,sizeof(guard));

            memcpy(
                &snapshot,&guard,
                sizeof(guard));

            require(
                hecs_prospect_dense(
                    &slot,&invalid,
                    &dense,&guard
                )==HECS_BUDGET,
                "dense_envelope_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "dense_output_conservation");

            require(
                hecs_prospect_compact(
                    &slot,&invalid,
                    &compact,&guard
                )==HECS_BUDGET,
                "compact_envelope_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "compact_output_conservation");

            envelope_checks+=2;
        }

        /*
         * Invalid observation identity.
         */

        {
            hecs_prospect_request invalid=
                request;

            invalid.key.observation=0;

            memset(&guard,0x5A,sizeof(guard));

            memcpy(
                &snapshot,&guard,
                sizeof(guard));

            require(
                hecs_prospect_compact(
                    &slot,&invalid,
                    &compact,&guard
                )==HECS_INVALID,
                "zero_observation_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "invalid_output_conservation");
        }

        require(
            memcmp(
                &slot_before,&slot,
                sizeof(slot))==0,
            "slot_conservation");

        require(
            memcmp(
                storage_before,storage,
                m.count*sizeof(double))==0,
            "coefficient_conservation");

        conservation_checks++;

        /*
         * Republish the same coefficients.
         * Even identical values must produce
         * a new publication revision.
         */

        if(i%8==0){
            hecs_revision old=revision;
            hecs_revision next;

            require(
                hecs_slot_publish(
                    &slot,&old,
                    &publication,&next
                )==HECS_OK,
                "republish");

            revision=next;

            require(
                revision.revision==
                    old.revision+1,
                "revision_increment");

            require(
                hecs_proposal_check(
                    &slot,&request.key,
                    &compact_out
                )!=HECS_OK,
                "stale_bank_proposal");

            {
                hecs_prospect_key current=
                    request.key;

                current.bank=revision;

                require(
                    hecs_proposal_check(
                        &slot,&current,
                        &compact_out
                    )!=HECS_OK,
                    "old_proposal_new_bank");
            }

            memset(&guard,0xA5,sizeof(guard));

            memcpy(
                &snapshot,&guard,
                sizeof(guard));

            require(
                hecs_prospect_compact(
                    &slot,&request,
                    &compact,&guard
                )!=HECS_OK,
                "stale_request");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "stale_output_conservation");

            stale_checks+=3;
        }
    }
}

int main(void)
{
    unsigned w,f,s;

    for(w=0;w<6;w++){
        for(f=1;f<=4;f++){
            for(s=0;s<Q_SEEDS;s++){
                exercise(
                    w,s+3000,
                    (hecs_family)f);
            }
        }
    }

    require(
        requests==24576,
        "request_total");

    require(
        accepted+abstained==requests,
        "decision_accounting");

    require(
        abstained>=768,
        "abstention_total");

    require(
        envelope_checks==requests*8,
        "envelope_accounting");

    require(
        forecast_checks==requests,
        "forecast_accounting");

    printf("FIT_BANKS=192\n");

    printf("REQUESTS=%llu\n",
        (unsigned long long)requests);

    printf("ACCEPTED=%llu\n",
        (unsigned long long)accepted);

    printf("ABSTAINED=%llu\n",
        (unsigned long long)abstained);

    printf("STALE_CHECKS=%llu\n",
        (unsigned long long)stale_checks);

    printf("ENVELOPE_CHECKS=%llu\n",
        (unsigned long long)envelope_checks);

    printf("FORECAST_CHECKS=%llu\n",
        (unsigned long long)forecast_checks);

    printf("CONSERVATION_CHECKS=%llu\n",
        (unsigned long long)conservation_checks);

    printf("REQUEST_BYTES=%zu\n",
        sizeof(hecs_prospect_request));

    printf("PROPOSAL_BYTES=%zu\n",
        sizeof(hecs_proposal));

    printf("FORECAST_RESULT_BYTES=%zu\n",
        sizeof(hecs_forecast_result));

    printf("TOTAL_CHECKS=%llu\n",
        (unsigned long long)checks);

    printf("BOUND_DIRECT_PARITY=PASS\n");
    printf("REVISION_INVALIDATION=PASS\n");
    printf("ENVELOPE_ENFORCEMENT=PASS\n");
    printf("OUTPUT_CONSERVATION=PASS\n");
    printf("BANK_CONSERVATION=PASS\n");
    printf("MECHANICAL_QUALIFICATION=PASS\n");

    return 0;
}
