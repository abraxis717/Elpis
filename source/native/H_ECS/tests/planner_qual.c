#include "hecs_compact.h"
#define main controlled_reference_main
#include "controlled_reference.c"
#undef main

#define D1_SEEDS 8
#define D1_EPISODES 128
#define D1_K 32
#define D1_H 16
#define D1_B 4
#define D1_BLOCKS 4

static const double alphabet[5]={
    -1.,-.5,0.,.5,1.
};

typedef struct {
    uint64_t decisions;
    uint64_t transitions;
    uint64_t refused;
    uint64_t abstained;
    uint64_t budget_checks;
    uint64_t compact_checks;
    double max_cost_error;
    double max_terminal_error;
} planner_metrics;

static double scaled(double a,double b)
{
    return fabs(a-b)/
        (1.+fmax(fabs(a),fabs(b)));
}

/*
 * Independent trajectory evaluation.
 *
 * Uses the qualified polynomial design
 * representation, not hecs_evaluate().
 */

static int reference_candidate(
    const model *m,
    const hecs_state *initial,
    const hecs_objective *objective,
    const hecs_limits *limits,
    const double *actions,
    unsigned horizon,
    double *cost,
    hecs_state *terminal)
{
    state s={
        initial->x[0],
        initial->x[1]
    };

    double c=0.;

    unsigned t,o,j;

    for(t=0;t<horizon;t++){
        double u=actions[t];

        state n={0.,0.};

        double dx,dy;

        if(!isfinite(u)||
           fabs(u)>limits->action_limit)
            return 0;

        for(o=0;o<2;o++){
            double row[DIM];
            double v=0.;

            design(
                m->family,s,u,o,row);

            for(j=0;j<m->count;j++)
                v+=row[j]*m->c[j];

            if(o)
                n.y=v;
            else
                n.x=v;
        }

        if(!isfinite(n.x)||
           !isfinite(n.y)||
           fabs(n.x)>limits->state_limit||
           fabs(n.y)>limits->state_limit)
            return 0;

        dx=n.x-objective->target.x[0];
        dy=n.y-objective->target.x[1];

        c+=
            objective->state_weight[0]*dx*dx+
            objective->state_weight[1]*dy*dy+
            objective->action_weight*u*u;

        s=n;

        if(!isfinite(c))
            return 0;
    }

    {
        double dx=
            s.x-objective->target.x[0];

        double dy=
            s.y-objective->target.x[1];

        c+=objective->terminal_weight*(
            objective->state_weight[0]*dx*dx+
            objective->state_weight[1]*dy*dy
        );
    }

    if(!isfinite(c))
        return 0;

    terminal->x[0]=s.x;
    terminal->x[1]=s.y;

    *cost=c;

    return 1;
}

static void compare_results(
    const hecs_result *a,
    const hecs_result *b)
{
    require(
        a->transitions==b->transitions,
        "dense_compact_transitions");

    require(
        a->evaluated==b->evaluated,
        "dense_compact_evaluated");

    require(
        a->refused==b->refused,
        "dense_compact_refused");

    require(
        a->selected==b->selected,
        "dense_compact_selected");

    if(a->selected!=UINT32_MAX){
        require(
            a->action==b->action,
            "dense_compact_action");

        require(
            a->cost==b->cost,
            "dense_compact_cost");

        require(
            a->terminal.x[0]==b->terminal.x[0]&&
            a->terminal.x[1]==b->terminal.x[1],
            "dense_compact_terminal");
    }
}

static void exercise(
    const model *m,
    unsigned world,
    unsigned seed,
    planner_metrics *metrics)
{
    hecs_bank bank={
        m->family,m->c,m->count
    };

    unsigned episode,j,t,b;

    rng_state=
        UINT64_C(271700001)+
        (uint64_t)world*1000033+
        (uint64_t)seed*7919;

    for(episode=0;
        episode<D1_EPISODES;
        episode++){

        hecs_state initial={{
            symmetric(),symmetric()
        }};

        hecs_objective objective={
            {{symmetric(),symmetric()}},
            {1.,1.},
            .02,
            0.
        };

        hecs_limits limits={
            4.,1.,D1_K*D1_H
        };

        double actions[D1_K*D1_H];
        uint8_t indices[D1_K*D1_BLOCKS];

        hecs_plan dense={
            D1_H,D1_K,
            actions,D1_K*D1_H
        };

        hecs_compact_plan compact={
            D1_H,D1_K,D1_B,
            alphabet,5,
            indices,D1_K*D1_BLOCKS
        };

        hecs_result rd={0},rc={0};

        hecs_state best_terminal={{0.,0.}};

        double best_cost=INFINITY;

        unsigned best=UINT32_MAX;
        unsigned valid=0;

        hecs_status sd,sc;

        for(j=0;j<D1_K;j++){
            for(b=0;b<D1_BLOCKS;b++){
                unsigned index=
                    (unsigned)(next_u64()%5);

                if(j==0)index=0;
                if(j==1)index=2;
                if(j==2)index=4;

                indices[j*D1_BLOCKS+b]=
                    (uint8_t)index;

                for(t=0;t<D1_B;t++)
                    actions[
                        j*D1_H+b*D1_B+t
                    ]=alphabet[index];
            }
        }

        /*
         * Force a subset of requests into
         * a narrow admissible state region.
         * Initial state remains valid.
         */

        if(episode%8==0){
            initial.x[0]*=.1;
            initial.x[1]*=.1;
            limits.state_limit=.12;
        }

        /*
         * Deliberately create a complete
         * candidate-refusal request.
         */

        if(episode%32==0)
            limits.action_limit=.1;

        if(episode%32==0){
            for(j=0;j<D1_K;j++){
                for(b=0;b<D1_BLOCKS;b++)
                    indices[
                        j*D1_BLOCKS+b
                    ]=4;

                for(t=0;t<D1_H;t++)
                    actions[j*D1_H+t]=1.;
            }
        }

        for(j=0;j<D1_K;j++){
            double cost;
            hecs_state terminal;

            int ok=reference_candidate(
                m,&initial,&objective,&limits,
                actions+j*D1_H,D1_H,
                &cost,&terminal);

            if(ok){
                valid++;

                if(cost<best_cost){
                    best=j;
                    best_cost=cost;
                    best_terminal=terminal;
                }
            }
        }

        sd=hecs_evaluate(
            &bank,&initial,&objective,
            &limits,&dense,&rd);

        sc=hecs_evaluate_compact(
            &bank,&initial,&objective,
            &limits,&compact,&rc);

        require(
            sd==sc,
            "dense_compact_status");

        require(
            sd==(valid?HECS_OK:HECS_ABSTAIN),
            "reference_status");

        compare_results(&rd,&rc);

        metrics->compact_checks++;

        require(
            rd.transitions<=limits.max_transitions,
            "transition_budget");

        require(
            rd.refused==D1_K-valid,
            "reference_refusal_count");

        metrics->transitions+=rd.transitions;
        metrics->refused+=rd.refused;

        if(valid){
            double e;

            require(
                rd.selected<D1_K,
                "selected_candidate_range");

            require(
                rd.action==
                actions[rd.selected*D1_H],
                "selected_first_action");

            /*
             * Compare objective value rather
             * than exact index for near-ties.
             */

            e=scaled(rd.cost,best_cost);

            metrics->max_cost_error=fmax(
                metrics->max_cost_error,e);

            require(
                e<=1e-10,
                "reference_optimal_cost");

            if(rd.selected==best){
                e=fmax(
                    scaled(
                        rd.terminal.x[0],
                        best_terminal.x[0]),
                    scaled(
                        rd.terminal.x[1],
                        best_terminal.x[1])
                );

                metrics->max_terminal_error=fmax(
                    metrics->max_terminal_error,e);

                require(
                    e<=1e-10,
                    "reference_terminal");
            }

            metrics->decisions++;
        }else{
            require(
                rd.selected==UINT32_MAX,
                "abstention_has_no_selection");

            metrics->abstained++;
        }

        /*
         * A budget one transition below the
         * declared worst case must refuse
         * before publishing a result.
         */

        {
            hecs_result guard,snapshot;

            hecs_limits insufficient=limits;

            insufficient.max_transitions=
                D1_K*D1_H-1;

            memset(&guard,0xA5,sizeof(guard));
            memcpy(&snapshot,&guard,sizeof(guard));

            require(
                hecs_evaluate(
                    &bank,&initial,&objective,
                    &insufficient,&dense,&guard)
                    ==HECS_BUDGET,
                "dense_budget_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "dense_budget_output_conservation");

            require(
                hecs_evaluate_compact(
                    &bank,&initial,&objective,
                    &insufficient,&compact,&guard)
                    ==HECS_BUDGET,
                "compact_budget_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "compact_budget_output_conservation");

            metrics->budget_checks+=2;
        }

        /*
         * Malformed compact index:
         * structural refusal, no publication.
         */

        {
            hecs_result guard,snapshot;
            uint8_t saved=indices[0];

            indices[0]=255;

            memset(&guard,0x5A,sizeof(guard));
            memcpy(&snapshot,&guard,sizeof(guard));

            require(
                hecs_evaluate_compact(
                    &bank,&initial,&objective,
                    &limits,&compact,&guard)
                    ==HECS_INVALID,
                "compact_index_refusal");

            require(
                memcmp(
                    &guard,&snapshot,
                    sizeof(guard))==0,
                "compact_index_output_conservation");

            indices[0]=saved;
        }
    }
}

int main(void)
{
    unsigned w,f,s;

    for(w=0;w<6;w++){
        for(f=1;f<=4;f++){
            planner_metrics p={0};

            for(s=0;s<D1_SEEDS;s++){
                model m={0};

                fit(
                    &m,w,s+1000,
                    (hecs_family)f);

                representation_check(&m);

                exercise(
                    &m,w,s+2000,&p);
            }

            require(
                p.decisions+p.abstained==
                    D1_SEEDS*D1_EPISODES,
                "request_accounting");

            printf(
                "ARM W=%u F=%u "
                "DECISIONS=%llu "
                "ABSTAINED=%llu "
                "TRANSITIONS=%llu "
                "REFUSED_CANDIDATES=%llu "
                "BUDGET_CHECKS=%llu "
                "COMPACT_CHECKS=%llu "
                "MAX_COST_ERROR=%.12g "
                "MAX_TERMINAL_ERROR=%.12g\n",
                w,f,
                (unsigned long long)p.decisions,
                (unsigned long long)p.abstained,
                (unsigned long long)p.transitions,
                (unsigned long long)p.refused,
                (unsigned long long)p.budget_checks,
                (unsigned long long)p.compact_checks,
                p.max_cost_error,
                p.max_terminal_error
            );
        }
    }

    printf(
        "DENSE_ACTION_BYTES=%zu\n",
        (size_t)D1_K*D1_H*sizeof(double));

    printf(
        "COMPACT_ACTION_BYTES=%zu\n",
        (size_t)D1_K*D1_BLOCKS+
        sizeof(alphabet));

    printf(
        "TOTAL_CHECKS=%llu\n",
        (unsigned long long)checks);

    printf("MECHANICAL_QUALIFICATION=PASS\n");

    return 0;
}
