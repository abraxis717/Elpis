#include "hecs.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define SEEDS 16
#define TRAIN 8192
#define TEST 1024
#define DIM 40
#define MAX_H 16
#define CANDIDATES 16

static uint64_t rng_state;
static uint64_t checks;

typedef struct {
    double x,y;
} state;

typedef struct {
    double g[DIM][DIM];
    double r[DIM];
} equations;

typedef struct {
    hecs_family family;
    unsigned count;
    double c[DIM];
} model;

typedef struct {
    double error[3];
    uint64_t points[3];
    uint64_t refused[3];

    double regret;
    double oracle_cost;
    double actual_cost;

    uint64_t decisions;
    uint64_t decision_refused;
    uint64_t oracle_matches;
    uint64_t pairs;
    uint64_t concordant;
} metrics;

static void require(int ok,const char *label)
{
    checks++;

    if(!ok){
        fprintf(stderr,
            "QUALIFICATION_FAILURE=%s\n",
            label);

        exit(1);
    }
}

static uint64_t next_u64(void)
{
    uint64_t z;

    rng_state+=UINT64_C(0x9e3779b97f4a7c15);

    z=rng_state;

    z=(z^(z>>30))*
      UINT64_C(0xbf58476d1ce4e5b9);

    z=(z^(z>>27))*
      UINT64_C(0x94d049bb133111eb);

    return z^(z>>31);
}

static double uniform01(void)
{
    return (double)(next_u64()>>11)*
           (1./9007199254740992.);
}

static double symmetric(void)
{
    return 2.*uniform01()-1.;
}

static double noise(void)
{
    return .5*(
        symmetric()+symmetric()+
        symmetric()+symmetric());
}

static state random_state(void)
{
    state s={symmetric(),symmetric()};

    return s;
}

static state plant(
    unsigned world,
    state s,
    double u,
    state disturbance)
{
    double x=s.x,y=s.y;

    state n={
        .72*x+.12*y+.18*u,
        -.15*x+.68*y+.09*u
    };

    double cubic=
        -.055*x*x*x+
         .035*x*y*y-
         .025*u*u*u;

    if(world==1){
        n.x+=.12*x*u-.08*y*y;
        n.y+=.10*x*y-.08*y*u;
    }

    if(world==2){
        n.x+=cubic+.08*x*u;
        n.y+=cubic-.06*y*u;
    }

    if(world==3||world==5){
        n.x+=cubic+.10*x*u;

        n.y+=
            .045*y*y*y-
            .04*x*x*y+
            .07*y*u*u;
    }

    if(world==4){
        n.x+=
            .15*sin(2.*x*u)-
            .08*tanh(2.*y);

        n.y+=
            .12*sin(2.*x*y)+
            .06*tanh(2.*u);
    }

    if(world==5){
        n.x+=.025*disturbance.x;
        n.y+=.025*disturbance.y;
    }

    return n;
}

/*
 * Canonical polynomial ordering:
 *
 * 1,x,y,u,xx,xy,xu,yy,yu,uu,
 * xxx,xxy,xxu,xyy,xyu,xuu,
 * yyy,yyu,yuu,uuu.
 */

static void features(
    state s,double u,double p[20])
{
    double x=s.x,y=s.y;

    p[0]=1.;
    p[1]=x;
    p[2]=y;
    p[3]=u;

    p[4]=x*x;
    p[5]=x*y;
    p[6]=x*u;
    p[7]=y*y;
    p[8]=y*u;
    p[9]=u*u;

    p[10]=x*x*x;
    p[11]=x*x*y;
    p[12]=x*x*u;
    p[13]=x*y*y;
    p[14]=x*y*u;
    p[15]=x*u*u;
    p[16]=y*y*y;
    p[17]=y*y*u;
    p[18]=y*u*u;
    p[19]=u*u*u;
}

/*
 * Shared cubic:
 * first output P(x,y,u);
 * second output P(x,y,u)+Q(x,y,u),
 * with Q of degree <=2.
 */

static void design(
    hecs_family family,
    state s,double u,
    unsigned output,
    double row[DIM])
{
    double p[20];

    unsigned i,n;

    memset(row,0,DIM*sizeof(double));

    features(s,u,p);

    if(family==HECS_CUBIC_SHARED){
        for(i=0;i<20;i++)
            row[i]=p[i];

        if(output)
            for(i=0;i<10;i++)
                row[20+i]=p[i];

        return;
    }

    n=family==HECS_AFFINE?4:
      family==HECS_QUADRATIC?10:20;

    for(i=0;i<n;i++)
        row[output*n+i]=p[i];
}

static void accumulate(
    equations *e,
    const double row[DIM],
    double target,
    unsigned n)
{
    unsigned i,j;

    for(i=0;i<n;i++){
        e->r[i]+=row[i]*target;

        for(j=0;j<n;j++)
            e->g[i][j]+=row[i]*row[j];
    }
}

/*
 * Offline reference fit.
 * Partial-pivot elimination with
 * explicit ridge regularization.
 */

static int solve(
    equations *e,double *out,
    unsigned n)
{
    unsigned i,j,k,p;

    for(i=0;i<n;i++)
        e->g[i][i]+=1e-8*TRAIN;

    for(k=0;k<n;k++){
        p=k;

        for(i=k+1;i<n;i++)
            if(fabs(e->g[i][k])>
               fabs(e->g[p][k]))
                p=i;

        if(fabs(e->g[p][k])<1e-14)
            return 0;

        if(p!=k){
            double v=e->r[p];

            e->r[p]=e->r[k];
            e->r[k]=v;

            for(j=k;j<n;j++){
                v=e->g[p][j];

                e->g[p][j]=e->g[k][j];
                e->g[k][j]=v;
            }
        }

        for(i=k+1;i<n;i++){
            double f=
                e->g[i][k]/e->g[k][k];

            for(j=k;j<n;j++)
                e->g[i][j]-=
                    f*e->g[k][j];

            e->r[i]-=f*e->r[k];
        }
    }

    for(i=n;i>0;i--){
        double v;

        k=i-1;
        v=e->r[k];

        for(j=k+1;j<n;j++)
            v-=e->g[k][j]*out[j];

        out[k]=v/e->g[k][k];

        if(!isfinite(out[k]))
            return 0;
    }

    return 1;
}

static void fit(
    model *m,unsigned world,
    unsigned seed,
    hecs_family family)
{
    equations e={0};

    unsigned t,o;

    m->family=family;

    m->count=(unsigned)
        hecs_coefficient_count(family);

    require(
        m->count==
            (family==HECS_AFFINE?8:
             family==HECS_QUADRATIC?20:
             family==HECS_CUBIC_SHARED?30:40),
        "coefficient_count");

    rng_state=
        UINT64_C(271400001)+
        (uint64_t)world*1000033+
        (uint64_t)seed*7919;

    for(t=0;t<TRAIN;t++){
        state s=random_state();

        double u=symmetric();

        state d={noise(),noise()};

        state n=plant(world,s,u,d);

        for(o=0;o<2;o++){
            double row[DIM];

            design(family,s,u,o,row);

            accumulate(
                &e,row,o?n.y:n.x,
                m->count);
        }
    }

    require(
        solve(&e,m->c,m->count),
        "offline_fit");
}

static int predict(
    const model *m,
    state s,double u,state *out)
{
    hecs_bank bank;
    hecs_limits limits={4.,1.,MAX_H};

    hecs_state z={{s.x,s.y}},n;

    bank.family=m->family;
    bank.coefficients=m->c;
    bank.count=m->count;

    if(hecs_predict(
        &bank,&z,u,&limits,&n)
        !=HECS_OK)
        return 0;

    out->x=n.x[0];
    out->y=n.x[1];

    return 1;
}

/*
 * Independently verify the fitted
 * coefficient ordering against the
 * actual native predictor.
 */

static void representation_check(
    const model *m)
{
    unsigned i,o,j;

    rng_state=UINT64_C(271499001);

    for(i=0;i<1024;i++){
        state s=random_state(),n;

        double u=symmetric();

        require(
            predict(m,s,u,&n),
            "representation_prediction");

        for(o=0;o<2;o++){
            double row[DIM],v=0.;

            design(m->family,s,u,o,row);

            for(j=0;j<m->count;j++)
                v+=row[j]*m->c[j];

            require(
                fabs(v-(o?n.y:n.x))
                <=1e-12*(1.+fabs(v)),
                "native_coefficient_parity");
        }
    }
}

static double error2(state a,state b)
{
    double x=a.x-b.x;
    double y=a.y-b.y;

    return x*x+y*y;
}

static void forecast_test(
    const model *m,
    unsigned world,unsigned seed,
    metrics *r)
{
    unsigned i,t,h;

    static const unsigned horizons[3]={
        1,4,16
    };

    rng_state=
        UINT64_C(271500001)+
        (uint64_t)world*1000033+
        (uint64_t)seed*7919;

    for(i=0;i<TEST;i++){
        state actual=random_state();
        state predicted=actual;

        int valid=1;

        h=0;

        for(t=1;t<=MAX_H;t++){
            double u=symmetric();

            state d={noise(),noise()};

            actual=plant(
                world,actual,u,d);

            if(valid){
                state n;

                valid=predict(
                    m,predicted,u,&n);

                if(valid)
                    predicted=n;
            }

            if(t==horizons[h]){
                if(valid){
                    r->error[h]+=
                        error2(actual,predicted);

                    r->points[h]++;
                }else{
                    r->refused[h]++;
                }

                h++;
            }
        }
    }
}

static void intervention_test(
    const model *m,
    unsigned world,unsigned seed,
    metrics *r)
{
    unsigned i,j,k,t;

    rng_state=
        UINT64_C(271600001)+
        (uint64_t)world*1000033+
        (uint64_t)seed*7919;

    for(i=0;i<TEST;i++){
        state initial=random_state();
        state target=random_state();

        double actual[CANDIDATES];
        double predicted[CANDIDATES];

        unsigned best_actual=0;
        unsigned best_predicted=0;

        int any_valid=0;

        /*
         * Identical disturbance realization
         * across all counterfactual arms.
         * Predictor never receives it.
         */

        state disturbances[MAX_H];

        for(t=0;t<MAX_H;t++){
            disturbances[t].x=noise();
            disturbances[t].y=noise();
        }

        for(j=0;j<CANDIDATES;j++){
            state a=initial,p=initial;

            double ca=0.,cp=0.;
            double u=0.;

            int valid=1;

            for(t=0;t<MAX_H;t++){
                if(t%4==0){
                    double sample=symmetric();

                    u=j==0?-1.:
                      j==1?0.:
                      j==2?1.:sample;
                }

                a=plant(
                    world,a,u,
                    disturbances[t]);

                ca+=error2(a,target)+
                    .02*u*u;

                if(valid){
                    state n;

                    valid=predict(m,p,u,&n);

                    if(valid){
                        p=n;

                        cp+=error2(p,target)+
                            .02*u*u;
                    }
                }
            }

            actual[j]=ca;
            predicted[j]=valid?cp:INFINITY;

            if(actual[j]<actual[best_actual])
                best_actual=j;

            if(valid &&
               (!any_valid||
                predicted[j]<
                predicted[best_predicted])){
                best_predicted=j;
                any_valid=1;
            }
        }

        if(!any_valid){
            r->decision_refused++;
            continue;
        }

        r->decisions++;

        r->oracle_matches+=
            best_actual==best_predicted;

        r->oracle_cost+=
            actual[best_actual];

        r->actual_cost+=
            actual[best_predicted];

        r->regret+=
            actual[best_predicted]-
            actual[best_actual];

        for(j=0;j<CANDIDATES;j++)
            for(k=j+1;k<CANDIDATES;k++){
                double da=actual[j]-actual[k];

                double dp=
                    predicted[j]-predicted[k];

                if(!isfinite(dp)||
                   fabs(da)<1e-12||
                   fabs(dp)<1e-12)
                    continue;

                r->pairs++;

                r->concordant+=
                    (da>0.)==(dp>0.);
            }
    }
}

int main(void)
{
    unsigned w,f,s,h;

    for(w=0;w<6;w++){
        for(f=1;f<=4;f++){
            for(s=0;s<SEEDS;s++){
                model m={0};
                metrics r={0};

                fit(
                    &m,w,s,
                    (hecs_family)f);

                representation_check(&m);

                forecast_test(&m,w,s,&r);

                intervention_test(&m,w,s,&r);

                printf(
                    "RESULT W=%u F=%u S=%u "
                    "BYTES=%zu",
                    w,f,s,
                    m.count*sizeof(double));

                for(h=0;h<3;h++){
                    unsigned horizon=
                        h==0?1:h==1?4:16;

                    require(
                        r.points[h]+r.refused[h]
                        ==TEST,
                        "forecast_accounting");

                    printf(
                        " RMSE%u=%.12g"
                        " REFUSED%u=%llu",
                        horizon,
                        r.points[h]?
                        sqrt(
                            r.error[h]/
                            (2.*r.points[h])):0.,
                        horizon,
                        (unsigned long long)
                            r.refused[h]);
                }

                require(
                    r.decisions+
                    r.decision_refused==TEST,
                    "decision_accounting");

                printf(
                    " REGRET=%.12g"
                    " ORACLE_COST=%.12g"
                    " ACTUAL_COST=%.12g"
                    " MATCHES=%llu"
                    " DECISIONS=%llu"
                    " DECISION_REFUSED=%llu"
                    " CONCORDANT=%llu"
                    " PAIRS=%llu\n",
                    r.regret,
                    r.oracle_cost,
                    r.actual_cost,
                    (unsigned long long)
                        r.oracle_matches,
                    (unsigned long long)
                        r.decisions,
                    (unsigned long long)
                        r.decision_refused,
                    (unsigned long long)
                        r.concordant,
                    (unsigned long long)
                        r.pairs);
            }
        }
    }

    printf("TOTAL_CHECKS=%llu\n",
           (unsigned long long)checks);

    printf("MECHANICAL_QUALIFICATION=PASS\n");

    return 0;
}
