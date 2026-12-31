#include <elpis/geodome_context.h>
#include <elpis/geodome_context_geometry.h>
#include "../GPTMonodromy/include/m0.h"
extern uint32_t m0_known_arc_label(uint32_t,uint32_t,uint32_t);
#include "hecs_typed_admission.h"
/* SPDX-License-Identifier: Apache-2.0 */
#include "borrowed.h"
#include "reusable_scheduler.h"
#include "turn_budget.h"
#include "shadow.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <float.h>
#include "elpis/sha256.h"
/* Bounded volatile ledger, included in the derived coordinator owning TU. */
static const ct_turn_budget tb_ceiling={{64,256,64,2048,512,4096,65536,393216,65536,256,GSC_MAX_VISITS,262144}};
typedef struct {uint8_t id[32];uint32_t count;} tb_source;
typedef struct {
    uint32_t open,n_sources;
    ct_turn_budget limit,used;
    elpis_ecs_c_session_coordinate pin;
    tb_source sources[256];
} tb_ledger;

/* Select the complete HARP batch ABI before transitive addressing includes. */
#include "harp/harp_batch_direct.h"
#include "harp/harp_address.c"
#include "harp/harp_authority.c"
#include "harp/harp_retirement.c"

#include "recurrent/recurrent_plane.h"
#include "recurrent/recurrent_transaction_private.h"

#include "recurrent/recurrent_binding_private.h"
_Static_assert(sizeof(rp_plane)==76048u,
               "recurrent plane ABI");

struct ct_runtime {
    ct_cell_overlay cell_overlay;
    ct_enrollment_overlay enrollment_overlay;
    ct_enrollment_entry *enrollment_entries;
    uint32_t enrollment_capacity;
    ct_gds_compact gds_overlay;
    ct_gds_workspace *gds_workspace;
    ct_gds_enrollment gds_enrollment;
    ct_gds_enrollment_workspace *gds_enrollment_workspace;
    hecs_funnel_state admission;

    gd_index *index; gdc_directory *context_directory; elpis_ecs_c_session *session; eve_store *evidence;
    gds_state *state; cgp_pool *pool;
    gsc_workspace *transport_workspace;
    uint32_t failed,width,mode,owns_session; uint64_t token; size_t payload;
    elpis_ecs_c_session_coordinate borrowed_pin;
    tb_ledger ledger; tb_ledger *budget;
    size_t context_component_ceiling;
    size_t context_peak_component;
    size_t context_turn_bytes;
    hau_state harp_authority;
    rp_plane recurrent;
};
int ct_budget_open(const ct_runtime*r){return r&&r->ledger.open;}
int ct_budget_start(ct_runtime*r,const ct_turn_budget*limit){
    if(!r||!limit)return CT_INVALID;
    if(r->token||r->ledger.open||
       r->admission.busy)return CT_BUSY;

    /*
     * Reserve revision headroom for turn closure.
     * Publication must preserve that headroom.
     */
    if(!r->admission.revision||
       r->admission.revision>=UINT64_MAX-1u)
        return CT_INVARIANT;
    for(unsigned i=0;i<TB_N;i++)if(limit->v[i]>tb_ceiling.v[i])return CT_FUEL;
    elpis_ecs_c_session_coordinate pin;int rc=elpis_ecs_c_session_read_coordinate(r->session,&pin);if(rc)return rc;
    memset(&r->ledger,0,sizeof r->ledger);r->ledger.limit=*limit;r->ledger.pin=pin;r->ledger.open=1;
    r->context_turn_bytes=0;
    r->admission.revision++;
    return 0;
}
int ct_budget_end(ct_runtime*r)
{
    if(!r||!r->ledger.open)return CT_INVALID;
    if(r->token||r->admission.busy)return CT_BUSY;

    memset(&r->ledger,0,sizeof r->ledger);

    /*
     * Cleanup must remain available at exhaustion.
     * Saturation permanently disables new admissions.
     */
    if(r->admission.revision<UINT64_MAX)
        r->admission.revision++;

    return 0;
}
int ct_budget_usage(const ct_runtime*r,ct_turn_budget*out){if(!r||!out||!r->ledger.open)return CT_INVALID;*out=r->ledger.used;return 0;}
/* Pointer to ledger is intentionally mutable through a const cognitive view:
 * queries do not mutate cognitive data but must charge the owning turn. */
static int tb_charge(const ct_runtime*r,ct_turn_budget cost){
    tb_ledger*b=r->budget;
    if(!b->open){
#if defined(CR5_REGRESSION_ALLOW_UNMETERED)
        return 0;
#else
        return CT_FUEL;
#endif
    }
    elpis_ecs_c_session_coordinate c;int rc=elpis_ecs_c_session_read_coordinate(r->session,&c);if(rc)return rc;
    if(c.instance!=b->pin.instance||c.generation!=b->pin.generation||memcmp(c.session,b->pin.session,32)||memcmp(c.state_root,b->pin.state_root,32))return CT_STALE;
    for(unsigned i=0;i<TB_N;i++)if(cost.v[i]>b->limit.v[i]-b->used.v[i])return CT_FUEL;
    for(unsigned i=0;i<TB_N;i++)b->used.v[i]+=cost.v[i];
    return 0;
}
static int tb_admit(ct_runtime*r,const eve_record*rec){
    int rc=tb_charge(r,(ct_turn_budget){.v={[TB_ADMISSIONS]=1}});if(rc||!r->ledger.open)return rc;
    if(!rec)return CT_INVALID;
    uint32_t limit=0;rc=elpis_ecs_c_session_check_evidence(r->session,rec->key.source,rec->source_version,rec->key.scope,&limit);if(rc)return rc;
    tb_ledger*b=&r->ledger;uint32_t i=0;for(;i<b->n_sources;i++)if(!memcmp(b->sources[i].id,rec->key.source,32))break;
    if(i==b->n_sources){if(i>=256)return CT_FUEL;memcpy(b->sources[i].id,rec->key.source,32);b->n_sources++;}
    if(b->sources[i].count>=limit)return EVE_TURN_LIMIT;
    b->sources[i].count++;return 0;
}










static cb_view ct_live_view(const ct_runtime *r)
{
    return (cb_view){
        r->index,
        r->state,
        r->pool,
        r->evidence
    };
}

static cb_view ct_stage_view(const ct_runtime *r)
{
    return (cb_view){
        r->index,
        r->state,
        r->pool,
        r->evidence
    };
}
static int current(const ct_runtime *r,const eve_coordinate *expected){
    if(!r||!expected)return CT_INVALID;
    eve_coordinate c;int rc=eve_coordinate_read(r->evidence,&c);if(rc)return rc;
    return c.store_instance==expected->store_instance&&c.revision==expected->revision&&
        c.session.instance==expected->session.instance&&c.session.generation==expected->session.generation&&
        !memcmp(c.session.session,expected->session.session,32)&&!memcmp(c.session.state_root,expected->session.state_root,32)?0:CT_STALE;
}
void ct_destroy(ct_runtime *r){if(r){
    if(r->context_directory)
        gdc_destroy(r->context_directory);
gsc_workspace_destroy(r->transport_workspace);eve_destroy(r->evidence);ct_gds_workspace_destroy(r->gds_workspace);
        ct_gds_enrollment_destroy(r->gds_enrollment_workspace);
        gds_destroy(r->state);cgp_destroy(r->pool);gd_destroy(r->index);if(r->owns_session&&r->session)elpis_ecs_c_session_destroy(r->session);free(r->enrollment_entries);free(r);}}
static int create_common(const ct_config *c,elpis_ecs_c_session *borrow,ct_runtime **out){
    if(!c||!out||!c->cells||c->cells>1024||!c->records||c->records>EVE_MAX_RECORDS||!c->links||c->links>EVE_MAX_LINKS||!c->width||c->width>GDS_MAX_WIDTH)return CT_INVALID;
    ct_runtime *r=calloc(1,sizeof *r);if(!r)return ELPIS_ECS_C_NOMEM;
    r->budget=&r->ledger;
    int rc=gd_create(&r->index);if(rc)goto fail;
    rc=gdc_create(1024u,&r->context_directory);
    if(rc)goto fail;

    if(borrow){r->session=borrow;}else{r->owns_session=1;rc=elpis_ecs_c_session_create(&c->session,&r->session);if(rc)goto fail;}
    rc=eve_create(r->session,c->records,c->links,&r->evidence);if(rc)goto fail;
    r->width=c->width;r->payload=sizeof *r+gd_payload_bytes(r->index);

    r->enrollment_capacity=c->cells;

    r->enrollment_entries=calloc(
        c->cells,sizeof(*r->enrollment_entries)
    );

    if(!r->enrollment_entries){
        rc=ELPIS_ECS_C_NOMEM;
        goto fail;
    }

    r->payload+=
        (size_t)c->cells*sizeof(*r->enrollment_entries);

    rc=gds_create(c->width,GDS_F64,c->cells,&r->state);
    if(rc)goto fail;

    gds_stats g;
    rc=gds_inspect(r->state,&g);
    if(rc)goto fail;
    r->payload+=g.payload_bytes;

    size_t numerical=0,topology=0;

    if(!ct_gds_workspace_plan(
            c->width,GDS_F64,c->cells,&numerical) ||
       !ct_gds_enrollment_plan(
            c->width,GDS_F64,c->cells,&topology)){
        rc=CT_INVARIANT;
        goto fail;
    }

    rc=ct_gds_workspace_create(c->width,GDS_F64,c->cells,&r->gds_workspace);
    if(rc!=GDS_OK)goto fail;
    rc=ct_gds_enrollment_create(c->width,GDS_F64,c->cells,&r->gds_enrollment_workspace);
    if(rc!=GDS_OK)goto fail;

    r->payload+=numerical+topology;

    rc=cgp_create(c->cells,&r->pool);
    if(rc)goto fail;

    cgp_stats p;
    rc=cgp_stats_read(r->pool,&p);
    if(rc)goto fail;

    r->payload+=p.payload_bytes;
    eve_stats e;rc=eve_inspect(r->evidence,&e);if(rc)goto fail;r->payload+=e.payload_bytes;
    if(c->width==3){
        rc=gsc_workspace_reserve(c->cells,c->width,&r->transport_workspace);if(rc)goto fail;
        r->payload+=gsc_workspace_bytes(r->transport_workspace);
    }
    r->admission.revision=1u;
    r->admission.mode=HECS_FUNNEL_HOLD;
    r->admission.busy=0u;
    *out=r;return 0;
fail:ct_destroy(r);return rc;
}
int ct_create(const ct_config *c,ct_runtime **out){return create_common(c,NULL,out);}
int ct_create_borrowed(elpis_ecs_c_session *session,uint32_t cells,uint32_t records,uint32_t links,uint32_t width,ct_runtime **out){
    if(!session)return CT_INVALID;
    ct_config c={.cells=cells,.records=records,.links=links,.width=width};
    return create_common(&c,session,out);
}
int ct_coordinate(const ct_runtime *r,eve_coordinate *out){return r?eve_coordinate_read(r->evidence,out):CT_INVALID;}
int ct_vertex_code(const ct_runtime *r,uint32_t vertex,uint32_t *out){return r?gd_vertex_code(r->index,vertex,out):CT_INVALID;}
int ct_stats_read(const ct_runtime *r,ct_stats *out){
    if(!r||!out)return CT_INVALID;
    gds_stats g;cgp_stats p;eve_stats e;int rc=gds_inspect(r->state,&g);if(rc)return rc;
    rc=cgp_stats_read(r->pool,&p);if(rc)return rc;rc=eve_inspect(r->evidence,&e);if(rc)return rc;
    gdc_stats context_stats;
    rc=gdc_inspect(r->context_directory,&context_stats);
    if(rc)return rc;
    size_t backing=0,live=0;
    rc=gdc_owned_usage(r->context_directory,&backing);
    if(rc)return rc;
    if(context_stats.metadata_bytes>SIZE_MAX-r->payload)
        return CT_INVARIANT;
    live=r->payload+context_stats.metadata_bytes;
    if(backing>SIZE_MAX-live)
        return CT_INVARIANT;
    live+=backing;
    *out=(ct_stats){g.resident,p.resident,e.records,e.locators,
        r->token!=0,r->failed,live};
    return 0;
}
int ct_entity_at(const ct_runtime *r,uint32_t i,elpis_ecs_c_entity *out){return r&&out?elpis_ecs_c_session_entity_at(r->session,i,out):CT_INVALID;}
int ct_next_entity(const ct_runtime *r,uint8_t k,const uint8_t l[32],uint8_t out[32]){return r&&l&&out?elpis_ecs_c_session_next_entity_id(r->session,k,l,out):CT_INVALID;}
int ct_source_transition(ct_runtime *r,const elpis_ecs_c_session_coordinate *e,const uint8_t event[512]){
    if(!r||!e||!event)return CT_INVALID;
    if(!r->owns_session)return CT_AUTHORITY;
    if(r->token||r->ledger.open)return CT_BUSY;
    /* No cognition anchors or retired persistence operations in this assay. */
    if(event[1]||!(event[0]==2||event[0]==3||event[0]==4||event[0]==14))return CT_INVALID;
    return elpis_ecs_c_session_transition(r->session,e,event,NULL);
}
int ct_begin(ct_runtime *r,const eve_coordinate *e,uint64_t *out){
    if(!r||!out)return CT_INVALID;
    if(r->token)return CT_BUSY;
    int rc=current(r,e);if(rc)return rc;
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_TX]=1}});if(rc)return rc;
    uint64_t t;rc=eve_begin(r->evidence,e,&t);if(rc)return rc;
    r->borrowed_pin=e->session;r->token=t;r->failed=0;r->mode=0;*out=t;return 0;
}

/*
 * Transaction-local materialization state.
 * No additional allocation or persistent component.
 */

static uint32_t ct_operation_mode(const ct_runtime *r)
{
    return r->mode;
}

static void ct_operation_mode_set(
    ct_runtime *r,uint32_t mode)
{
    r->mode=mode;
}

static int poison(ct_runtime *r,int rc);



static int active(ct_runtime *r,uint64_t t){
    if(!r)return CT_INVALID;
    if(!t||t!=r->token)return CT_TOKEN;
#if !defined(CR5_REGRESSION_ALLOW_UNMETERED)
    if(!r->ledger.open){r->failed=1;return CT_FUEL;}
#endif
    if(r->failed)return CT_POISONED;
    if(!r->owns_session){
        elpis_ecs_c_session_coordinate c;int rc=elpis_ecs_c_session_read_coordinate(r->session,&c);
        if(!rc&&(c.instance!=r->borrowed_pin.instance||c.generation!=r->borrowed_pin.generation||memcmp(c.session,r->borrowed_pin.session,32)||memcmp(c.state_root,r->borrowed_pin.state_root,32)))rc=ELPIS_ECS_C_STALE;
        if(rc){r->failed=1;return rc;}
    }
    return 0;
}
static int poison(ct_runtime *r,int rc){if(rc)r->failed=1;return rc;}
int ct_enroll(ct_runtime *r,uint64_t t,uint32_t code,const double *row,const double *initial,const eve_record *rec){
    int rc=active(r,t);if(rc)return rc;
    if(ct_operation_mode(r)>=2)return poison(r,CT_MODE);
    if(!row||!initial||!rec)return poison(r,CT_INVALID);
    uint32_t vertex;
    rc=gd_resolve_code(r->index,code,&vertex);if(rc)return poison(r,rc);
    rc=tb_admit(r,rec);if(rc)return poison(r,rc);
    ct_operation_mode_set(r,1);
    gds_handle g;
    cgp_handle c;
    eve_locator loc;

    if(!r->gds_enrollment.ready){
        if(!ct_gds_enrollment_begin(
                &r->gds_enrollment,
                r->state,
                r->gds_enrollment_workspace))
            return poison(r,CT_INVARIANT);
    }

    rc=ct_gds_enrollment_prepare(
        &r->gds_enrollment,vertex,row,r->width,&g
    );

    if(rc)return poison(r,rc);

    if(!r->enrollment_overlay.ready){

        if(!ct_enrollment_begin(
            &r->enrollment_overlay,
            r->pool,
            r->enrollment_entries,
            r->enrollment_capacity
        ))
            return poison(r,CT_INVARIANT);
    }

    rc=ct_enrollment_prepare(
        &r->enrollment_overlay,
        vertex,initial,&c
    );

    if(rc)
        return poison(r,rc);

    cb_view v=ct_stage_view(r);rc=ct_enrollment_locator(&v,&r->enrollment_overlay,&r->gds_enrollment,code,&loc);if(rc)return poison(r,rc);
    return poison(r,ct_enrollment_admit(&v,&r->enrollment_overlay,&r->gds_enrollment,t,rec,&loc));
}
int ct_attach(ct_runtime *r,uint64_t t,uint32_t code,const eve_record *rec){
    int rc=active(r,t);if(rc)return rc;
    if(ct_operation_mode(r)>=2)return poison(r,CT_MODE);
    if(!rec)return poison(r,CT_INVALID);

    cb_view observed=ct_stage_view(r);eve_locator l;
    rc=ct_enrollment_locator(&observed,&r->enrollment_overlay,&r->gds_enrollment,code,&l);if(rc)return poison(r,rc);
    rc=tb_admit(r,rec);if(rc)return poison(r,rc);
    ct_operation_mode_set(r,1);
    /*
     * Evidence-only attachment does not mutate GDS or CGC.
     * Preserve an existing enrollment shadow when present.
     */
    cb_view v=ct_stage_view(r);
    rc=ct_enrollment_locator(&v,&r->enrollment_overlay,&r->gds_enrollment,code,&l);if(rc)return poison(r,rc);
    return poison(r,ct_enrollment_admit(&v,&r->enrollment_overlay,&r->gds_enrollment,t,rec,&l));
}
_Static_assert(sizeof(double)==8 && DBL_MANT_DIG==53 && DBL_MAX_EXP==1024 && FLT_RADIX==2,"binary64 required");
int ct_support_digest(const double *x,const double *y,uint8_t out[32]){
    if(!x||!y||!out)return CT_INVALID;
    for(unsigned i=0;i<CGR_SUPPORT;i++)if(x[i*CGR_INPUTS+4]!=1.0)return CT_INVALID;
    static const char domain[]="elpis.cgc.r97w.support.v1";
    elpis_sha256_ctx h;elpis_sha256_init(&h);elpis_sha256_update(&h,domain,sizeof domain-1);
    for(unsigned b=0;b<2;b++){
        const double *p=b?y:x;unsigned n=CGR_SUPPORT*(b?CGR_OUTPUTS:CGR_INPUTS);
        for(unsigned i=0;i<n;i++){
            if(!isfinite(p[i]))return CGR_NONFINITE;
            uint64_t bits;uint8_t le[8];memcpy(&bits,p+i,8);
            for(unsigned j=0;j<8;j++)le[j]=(uint8_t)(bits>>(8*j));
            elpis_sha256_update(&h,le,8);
        }
    }
    uint8_t digest[32];elpis_sha256_final(&h,digest);memcpy(out,digest,32);return 0;
}

static int ct_transaction_locator(
    const ct_runtime *r,
    const cb_view *v,
    uint32_t code,
    eve_locator *out)
{
    eve_locator l;
    int rc=cb_locator(v,code,&l);
    if(rc)return rc;

    const ct_cell_overlay *o=&r->cell_overlay;

    if(o->ready && l.vertex==o->handle.key){
        const cgp_handle *h=&o->handle;

        if(l.cell_owner!=h->owner ||
           l.cell_epoch!=h->epoch ||
           l.cell_generation!=h->generation ||
           l.cell_slot!=h->slot ||
           l.cell_key!=h->key ||
           l.cell_revision!=o->revision)
            return CB_STALE_LOCATOR;

        cgr_info info;

        rc=ct_cell_inspect(
            o,&info
        );

        if(rc)return rc;

        if(info.active ||
           o->revision==UINT64_MAX ||
           info.revision!=o->revision+1u)
            return CB_INVARIANT;

        l.cell_revision=info.revision;
    }

    *out=l;
    return 0;
}

int ct_adapt(ct_runtime *r,uint64_t t,uint32_t code,const eve_key *key,const uint8_t id[32],const double *x,const double *y){
    int rc=active(r,t);if(rc)return rc;
    if(ct_operation_mode(r))return poison(r,CT_MODE);
    if(!key||!id||!x||!y)return poison(r,CT_INVALID);
    cb_view live=ct_live_view(r);
    eve_coordinate c;eve_locator old,next;eve_answer a;
    rc=eve_coordinate_read(r->evidence,&c);if(rc)return poison(r,rc);
    rc=cb_locator(&live,code,&old);if(rc)return poison(r,rc);
    uint8_t digest[32];rc=ct_support_digest(x,y,digest);if(rc)return poison(r,rc);
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});if(rc)return poison(r,rc);
    rc=eve_lookup(r->evidence,&c,key,&a);if(rc)return poison(r,rc);
    if(a.locators>EVE_MAX_LINKS||a.records>EVE_MAX_RECORDS)return poison(r,CB_INVARIANT);
    unsigned found=0;
    for(uint32_t offset=0;offset<a.locators;){
        eve_member page[16];uint32_t n=0,limit=a.locators-offset;if(limit>16)limit=16;
        rc=eve_page(r->evidence,&c,key,offset,limit,page,&n);if(rc)return poison(r,rc);
        if(n!=limit)return poison(r,CB_INVARIANT);
        for(uint32_t j=0;j<n;j++){
            rc=cb_validate(&live,&page[j].locator);if(rc)return poison(r,rc);
            if(page[j].locator.vertex==old.vertex&&!memcmp(page[j].record.id,id,32))found++;
        }
        offset+=n;
    }
    if(!a.records||a.distinct_conflict||memcmp(a.target,digest,32))return poison(r,CT_AUTHORITY);
    if(found!=1)return poison(r,CT_AUTHORITY);
    rc=tb_charge(r,(ct_turn_budget){.v={[TB_EPISODES]=1,[TB_ROWS]=CGR_SUPPORT,[TB_STEPS]=CGR_STEPS}});if(rc)return poison(r,rc);

cgp_handle handle;

    rc=cgp_handle_of(live.pool,old.vertex,&handle);
    if(rc)return poison(r,rc);

    if(!ct_cell_materialize(
        live.pool,
        &handle,
        &r->cell_overlay
    ))return poison(r,CT_INVARIANT);

    rc=ct_cell_adapt(
        &r->cell_overlay,t,x,y
    );

    if(rc)return poison(r,rc);

    cb_view stage=ct_stage_view(r);

    rc=ct_transaction_locator(r,&stage,code,&next);
    if(rc)return poison(r,rc);

    rc=ct_eve_rebind(r->evidence,t,&old,&next);if(rc)return poison(r,rc);
    ct_operation_mode_set(r,2);return 0;
}
typedef struct {const cgp_pool *pool;uint32_t mode;
    const ct_cell_overlay *overlay;
    uint32_t monodromy;
} ct_transport_context;
static int ct_message_base(void *opaque,uint32_t arc,uint32_t u,uint32_t v,const double *row,uint32_t w,double *out){
    (void)arc;(void)v;
    const ct_transport_context *ctx=opaque;
    if(w!=3)return CT_INVALID;
    if(ctx->mode==CT_TRANSPORT_IDENTITY){memcpy(out,row,3*sizeof(double));return 0;}
    cgp_handle h;int rc=cgp_handle_of(ctx->pool,u,&h);if(rc)return rc;
    const double x[5]={row[0],row[1],row[2],0.0,1.0};
    if(ctx->overlay->ready &&
       u==ctx->overlay->handle.key){

        const cgp_handle *o=&ctx->overlay->handle;

        if(h.owner!=o->owner ||
           h.epoch!=o->epoch ||
           h.generation!=o->generation ||
           h.slot!=o->slot ||
           h.key!=o->key)
            return CB_STALE_LOCATOR;

        return ct_cell_query(
            ctx->overlay,
            CGR_SLOW,x,1,out
        );
    }

    return cgp_query(ctx->pool,&h,CGR_SLOW,x,1,out);
}

/*
 * Candidate numerical representation of S3.
 * Status-returning qualified monodromy ABI.
 *
 * Supports aliasing. Publishes output only
 * after the complete action has succeeded.
 */
int ct_monodromy_message(
    uint32_t op,
    const double row[3],
    double out[3]
){
    if(op>=6||!row||!out)
        return CT_INVALID;

    double next[3];

    for(unsigned i=0;i<3;i++){
        unsigned j=0;

        if(m0_apply(op,i,&j)!=0||j>=3)
            return CT_INVARIANT;

        next[j]=row[i];
    }

    memcpy(out,next,sizeof(next));

    return 0;
}

/*
 * Existing numerical operator followed by
 * the actual directed physical arc action.
 */
static int ct_message(
    void *opaque,
    uint32_t arc,
    uint32_t u,
    uint32_t v,
    const double *row,
    uint32_t w,
    double *out
){
    const ct_transport_context *ctx=opaque;

    if(!ctx->monodromy)
        return ct_message_base(
            opaque,arc,u,v,row,w,out
        );

    if(w!=3)
        return CT_INVALID;

    double message[3];

    int rc=ct_message_base(
        opaque,arc,u,v,row,w,message
    );

    if(rc)
        return rc;

    uint32_t op=m0_known_arc_label(
        arc,u,v
    );

    return ct_monodromy_message(
        op,message,out
    );
}

static int ct_inbox(void *opaque,uint32_t vertex,const double *old,const gsc_message *messages,uint32_t n,uint32_t w,double *out){
    (void)opaque;(void)vertex;(void)old;
    if(!n||w!=3)return CT_INVALID;
    for(uint32_t j=0;j<w;j++){double sum=0.0;for(uint32_t i=0;i<n;i++)sum+=messages[i].row[j];out[j]=sum/(double)n;}
    return 0;
}
static int ct_propagate_impl(ct_runtime *r,uint64_t t,const uint32_t *codes,uint32_t n,
                 const uint32_t *arcs,uint32_t m,const uint32_t *seeds,uint32_t ns,
                 gsc_limits limits,uint32_t mode,uint32_t monodromy,gsc_stats *out){
    int rc=active(r,t);if(rc)return rc;
    if(ct_operation_mode(r) && (ct_operation_mode(r)!=2 || mode!=CT_TRANSPORT_CGC))return poison(r,CT_MODE);
    if(!codes||!seeds||!out||!n||n>GSC_MAX_ENROLLED||!ns||ns>n||m>6*n||(!arcs&&m)||r->width!=3||mode>CT_TRANSPORT_CGC)return poison(r,CT_INVALID);
    if(r->ledger.open){
        if(!limits.max_active||limits.max_active>GSC_MAX_ENROLLED||!limits.max_rounds||limits.max_rounds>GSC_MAX_ROUNDS||!limits.max_visits||limits.max_visits>GSC_MAX_VISITS)return poison(r,CT_FUEL);
    }

    cb_view observed=ct_stage_view(r);
    gds_handle hs[GSC_MAX_ENROLLED];uint32_t vertices[GSC_MAX_ENROLLED];
    for(uint32_t i=0;i<n;i++){
        eve_locator l;rc=ct_transaction_locator(r,&observed,codes[i],&l);if(rc)return poison(r,rc);
        rc=gds_handle_of(observed.state,l.vertex,&hs[i]);if(rc)return poison(r,rc);
    }
    for(uint32_t i=0;i<ns;i++){rc=gd_resolve_code(r->index,seeds[i],&vertices[i]);if(rc)return poison(r,rc);}
    gsc_scheduler *s=NULL;

    /*
     * Prepare topology and seed frontier against the
     * currently authoritative transaction view.
     * Neither operation mutates geometric cell state.
     */
    rc=gsc_workspace_bind(
        r->transport_workspace,
        r->state,
        r->index,hs,n,arcs,m,limits,&s
    );
    if(rc)return poison(r,rc);

    rc=gsc_start(s,vertices,ns);
    if(rc)goto done;

    if(r->ledger.open){
        rc=tb_charge(r,(ct_turn_budget){.v={
            [TB_PANEL]=n,
            [TB_ARCS]=m,
            [TB_SEEDS]=ns,
            [TB_ROUNDS]=limits.max_rounds,
            [TB_VISITS]=limits.max_visits,
            [TB_ACTIVE_ROUNDS]=
                (uint64_t)limits.max_active*limits.max_rounds
        }});
        if(rc)goto done;
    }

    /*
     * Topology remains committed and immutable.
     * Borrow only the transaction's numerical overlay.
     */
    if(r->gds_enrollment.ready ||
       r->enrollment_overlay.ready ||
       r->gds_overlay.ready){
        rc=CT_INVARIANT;
        goto done;
    }

    if(!ct_gds_compact_begin(
        &r->gds_overlay,
        r->state,
        r->gds_workspace
    )){
        rc=CT_INVARIANT;
        goto done;
    }

    cb_view v=ct_stage_view(r);

    rc=gsc_workspace_bind_overlay(
        r->transport_workspace,
        &r->gds_overlay
    );
    if(rc)goto done;

    ct_transport_context ctx={
        v.pool,mode,
        &r->cell_overlay,
        monodromy
    };gsc_stats result;
    for(uint32_t i=0;i<limits.max_rounds;i++){
        gsc_round round;rc=gsc_step(s,ct_message,ct_inbox,&ctx,&round);if(rc)goto done;
        if(round.status==GSC_ACTIVE_BUDGET||round.status==GSC_ARC_BUDGET){rc=CT_FUEL;goto done;}
        if(round.status==GSC_QUIESCENT)break;
        if(round.status!=GSC_RUNNING){rc=CT_INVARIANT;goto done;}
    }
    rc=gsc_inspect(s,&result);if(rc)goto done;
done:{gsc_rc clear=gsc_workspace_clear(r->transport_workspace);if(clear&&!rc)rc=CT_INVARIANT;}
    if(rc)return poison(r,rc);
    ct_operation_mode_set(r,(ct_operation_mode(r)==2)?4:3);*out=result;return 0;
}

/* Historical propagation ABI. */
int ct_propagate(
    ct_runtime *r,uint64_t t,
    const uint32_t *codes,uint32_t n,
    const uint32_t *arcs,uint32_t m,
    const uint32_t *seeds,uint32_t ns,
    gsc_limits limits,uint32_t mode,
    gsc_stats *out
){
    return ct_propagate_impl(
        r,t,codes,n,arcs,m,seeds,ns,
        limits,mode,0,out
    );
}

/* Explicit arc-dependent numerical transport. */
int ct_propagate_monodromy(
    ct_runtime *r,uint64_t t,
    const uint32_t *codes,uint32_t n,
    const uint32_t *arcs,uint32_t m,
    const uint32_t *seeds,uint32_t ns,
    gsc_limits limits,uint32_t mode,
    gsc_stats *out
){
    return ct_propagate_impl(
        r,t,codes,n,arcs,m,seeds,ns,
        limits,mode,1,out
    );
}

static int ct_commit_authoritative(ct_runtime *r,uint64_t t,eve_receipt *out){
    int rc=active(r,t);if(rc)return rc;if(!out)return poison(r,CT_INVALID);
    /* All staging work is done, no external access or concurrent callbacks.
     * Evidence commit is the last fallible call. Nothing after it can refuse. */
    if(r->cell_overlay.ready){

        if(!ct_cell_publish_ready(
               r->pool,
               &r->cell_overlay
           ))
            return poison(r,CT_INVARIANT);
    }

    if(r->gds_overlay.ready){
        if(r->gds_enrollment.ready ||
           r->enrollment_overlay.ready ||
           r->gds_overlay.live!=r->state ||
           r->gds_overlay.scratch!=r->gds_workspace ||
           !ct_gds_compact_publish_ready(
               &r->gds_overlay
           ))
            return poison(r,CT_INVARIANT);
    }

    eve_receipt receipt;
    if(r->enrollment_overlay.ready){

        if(r->cell_overlay.ready ||
           r->gds_overlay.ready ||
           !r->gds_enrollment.ready ||
            r->gds_enrollment.live!=r->state ||
            r->gds_enrollment.scratch!=r->gds_enrollment_workspace ||
            !ct_gds_enrollment_publish_ready(&r->gds_enrollment) ||
            ct_gds_enrollment_count(&r->gds_enrollment)!=
                r->enrollment_overlay.count ||
           r->enrollment_overlay.live !=
               r->pool ||
           !ct_enrollment_publish_ready(
               &r->enrollment_overlay
           ))
            return poison(r,CT_INVARIANT);
    }

if((r->gds_enrollment.ready!=0) !=
       (r->enrollment_overlay.ready!=0))
        return poison(r,CT_INVARIANT);

    if(r->enrollment_overlay.ready){
        for(uint32_t i=0;i<r->enrollment_overlay.count;i++){
            const cgp_handle *cell=
                &r->enrollment_overlay.entries[i].handle;
            gds_handle state;

            if(ct_gds_enrollment_handle_of(
                    &r->gds_enrollment,cell->key,&state)!=GDS_OK)
                return poison(r,CT_INVARIANT);

            gds_handle committed;

            if(gds_handle_of(
                    r->state,cell->key,&committed)==GDS_OK)
                return poison(r,CT_INVARIANT);
        }
    }

    rc=eve_commit(r->evidence,t,&receipt);if(rc)return poison(r,rc);
    if(r->cell_overlay.ready){
        ct_cell_publish(
            r->pool,
            &r->cell_overlay
        );
    }

    if(r->gds_overlay.ready)
        ct_gds_compact_publish(
            &r->gds_overlay,
            r->state
        );

    ct_gds_compact_discard(&r->gds_overlay);

    if(r->enrollment_overlay.ready){
        ct_gds_enrollment_publish(&r->gds_enrollment,r->state);


        ct_enrollment_publish(
            r->pool,
            &r->enrollment_overlay
        );
    }

    ct_enrollment_discard(
        &r->enrollment_overlay
    );

ct_cell_discard(&r->cell_overlay);

    ct_gds_enrollment_discard(&r->gds_enrollment);
    r->token=0;r->failed=0;r->mode=0;*out=receipt;return 0;
}

/*
 * Private serialized admission context.
 * No pointer escapes this synchronous stack frame.
 */
typedef struct {
    ct_runtime *runtime;
    eve_receipt *receipt;
    int result;
} ct_commit_admission_context;

_Static_assert(
    sizeof(eve_coordinate)==sizeof(hecs_native_coordinate),
    "native coordinate size mismatch"
);

static int ct_commit_admission_sample(
    void *owner,
    hecs_native_coordinate *coordinate,
    uint64_t *transaction)
{
    ct_commit_admission_context *ctx=owner;
    eve_coordinate current;

    ctx->result=ct_coordinate(ctx->runtime,&current);

    if(ctx->result)
        return 1;

    memcpy(coordinate,&current,sizeof(current));
    *transaction=ctx->runtime->token;
    return 0;
}

static int ct_commit_admission_apply(
    void *owner,
    const hecs_native_request *request)
{
    ct_commit_admission_context *ctx=owner;

    if(request->operation!=HECS_NATIVE_COMMIT){
        ctx->result=CT_INVALID;
        return 1;
    }

    ctx->result=ct_commit_authoritative(
        ctx->runtime,
        request->transaction,
        ctx->receipt
    );

    return ctx->result!=0;
}

int ct_commit(ct_runtime *r,uint64_t token,eve_receipt *out)
{
    ct_commit_admission_context ctx;
    hecs_native_request request;
    hecs_funnel_status admission;

    /*
     * Preserve the original invalid-token/output semantics.
     * Invalid calls never reach the authoritative writer.
     */
    if(!r || !out)
        return CT_INVALID;

    if(!token || token!=r->token)
        return CT_TOKEN;

    if(r->ledger.open&&
       r->admission.revision>=UINT64_MAX-1u)
        return CT_INVARIANT;


    ctx.runtime=r;
    ctx.receipt=out;
    ctx.result=0;

    admission=hecs_native_observe(
        &r->admission,
        &ctx,
        ct_commit_admission_sample,
        HECS_NATIVE_COMMIT,
        0,
        &request
    );

    if(admission==HECS_FUNNEL_OK){
        admission=hecs_native_admit(
            &r->admission,
            &ctx,
            ct_commit_admission_sample,
            ct_commit_admission_apply,
            &request
        );
    }

    if(admission==HECS_FUNNEL_OK)
        return 0;

    if(ctx.result)
        return ctx.result;

    switch(admission){
        case HECS_FUNNEL_STALE:
            return CT_STALE;
        case HECS_FUNNEL_EXHAUSTED:
            return CT_INVARIANT;
        case HECS_FUNNEL_OWNER_FAILED:
            return CT_AUTHORITY;
        default:
            return CT_INVALID;
    }
}

int ct_abort(ct_runtime *r,uint64_t t){
    if(!r||!t||r->token!=t)return CT_TOKEN;
    int rc=eve_abort(r->evidence,t);if(rc)return rc;

    ct_gds_compact_discard(&r->gds_overlay);
    ct_enrollment_discard(&r->enrollment_overlay);
    ct_gds_enrollment_discard(&r->gds_enrollment);
    ct_cell_discard(&r->cell_overlay);
    r->token=0;r->failed=0;r->mode=0;return 0;
}
int ct_lookup(const ct_runtime *r,const eve_coordinate *e,const eve_key *k,eve_answer *out){if(!r)return CT_INVALID;int rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});if(rc)return rc;cb_view v=ct_live_view(r);return cb_lookup(&v,e,k,out);}
int ct_read(const ct_runtime *r,const eve_coordinate *e,uint32_t code,double *row,uint32_t width,double *slow,double *fast,eve_locator *loc){
    if(!r||!row||!slow||!fast||!loc||width!=r->width)return CT_INVALID;
    int rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});if(rc)return rc;
    rc=current(r,e);if(rc)return rc;
    cb_view v=ct_live_view(r);eve_locator l;rc=cb_locator(&v,code,&l);if(rc)return rc;
    gds_handle g; cgp_handle c;double tmp[GDS_MAX_WIDTH],s[CGR_PARAMS],f[CGR_PARAMS];
    rc=gds_handle_of(v.state,l.vertex,&g);if(rc)return rc;rc=cgp_handle_of(v.pool,l.vertex,&c);if(rc)return rc;
    rc=gds_read(v.state,&g,tmp,width);if(rc)return rc;rc=cgp_copy_bank(v.pool,&c,CGR_SLOW,s);if(rc)return rc;rc=cgp_copy_bank(v.pool,&c,CGR_FAST,f);if(rc)return rc;
    memcpy(row,tmp,width*sizeof(double));memcpy(slow,s,sizeof s);memcpy(fast,f,sizeof f);*loc=l;return 0;
}

#include <stdint.h>
#include <stddef.h>

static int r1d_add(size_t *total,size_t value)
{
    if(value>SIZE_MAX-*total)return 0;
    *total+=value;
    return 1;
}


extern int ct_pool_payload_plan(uint32_t,size_t*);
extern int ct_state_payload_plan(uint32_t,uint32_t,size_t*);
extern int ct_evidence_payload_plan(uint32_t,uint32_t,size_t*);
extern int ct_index_payload_plan(size_t*);
extern int ct_scheduler_payload_plan(uint32_t,uint32_t,size_t*);

/*
 * Borrowed RuntimeCore component payload.
 * Session and Rust Context are charged separately by Rust.
 * No allocation, callbacks, session access or state mutation.
 */
static int ct_residency_payload_plan_base(
    uint32_t cells,uint32_t records,uint32_t links,
    uint32_t width,size_t *out)
{
    if(!out||!cells||cells>1024||
       !records||records>EVE_MAX_RECORDS||
       !links||links>EVE_MAX_LINKS||
       !width||width>GDS_MAX_WIDTH)
        return CT_INVALID;

    size_t total=sizeof(ct_runtime);
    size_t index=0,state=0,pool=0,evidence=0,scheduler=0;

    if(!ct_index_payload_plan(&index)||
       !ct_state_payload_plan(width,cells,&state)||
       !ct_pool_payload_plan(cells,&pool)||
       !ct_evidence_payload_plan(records,links,&evidence))
        return CT_INVALID;

    if(width==3 &&
       !ct_scheduler_payload_plan(cells,width,&scheduler))
        return CT_INVALID;

    if(!r1d_add(&total,index)||
       !r1d_add(&total,evidence)||
       !r1d_add(&total,scheduler))
        return CT_INVARIANT;

    size_t numerical=0,topology=0;

    if(!ct_gds_workspace_plan(
            width,GDS_F64,cells,&numerical) ||
       !ct_gds_enrollment_plan(
            width,GDS_F64,cells,&topology))
        return CT_INVALID;

    if(!r1d_add(&total,state) ||
       !r1d_add(&total,numerical) ||
       !r1d_add(&total,topology))
        return CT_INVARIANT;

    if(!r1d_add(&total,pool))
        return CT_INVARIANT;


    if(!r1d_add(
        &total,
        (size_t)cells*sizeof(ct_enrollment_entry)
    ))
        return CT_INVARIANT;

    *out=total;
    return 0;
}

int ct_residency_payload_plan(
    uint32_t cells,
    uint32_t records,
    uint32_t links,
    uint32_t width,
    size_t *out)
{
    size_t base=0, metadata=0;
    int rc;

    if(!out)
        return CT_INVALID;

    rc=ct_residency_payload_plan_base(
        cells,records,links,width,&base
    );

    if(rc)
        return rc;

    rc=gdc_metadata_plan(1024u,&metadata);

    if(rc)
        return rc;

    if(metadata>SIZE_MAX-base)
        return CT_INVARIANT;

    *out=base+metadata;
    return 0;
}



/*
 * Governor observations are produced only within the
 * serialized native owner domain.
 *
 * Mode eligibility does not authorize concrete work.
 * REFINE requires a separately admitted operation.
 */
int ct_governor_observe(
    const ct_runtime *r,
    ct_governor_observation *out)
{
    ct_governor_observation next;
    unsigned i;
    int rc;

    if(!r||!out)return CT_INVALID;
    if(r->admission.busy)return CT_INVALID;
    if(!r->admission.revision)return CT_INVARIANT;

    memset(&next,0,sizeof(next));

    rc=eve_coordinate_read(
        r->evidence,&next.coordinate);
    if(rc)return rc;

    next.abi=CT_GOVERNOR_ABI;
    next.admission_revision=r->admission.revision;
    next.transaction=r->token;
    next.mode=r->admission.mode;
    next.turn_open=r->ledger.open!=0;
    next.poisoned=r->failed!=0;

    next.eligible_modes=CT_GOVERNOR_MODE_HOLD;

    if(r->ledger.open){
        elpis_ecs_c_session_coordinate c;

        rc=elpis_ecs_c_session_read_coordinate(
            r->session,&c);
        if(rc)return rc;

        if(c.instance!=r->ledger.pin.instance||
           c.generation!=r->ledger.pin.generation||
           memcmp(c.session,r->ledger.pin.session,32)||
           memcmp(c.state_root,r->ledger.pin.state_root,32))
            return CT_STALE;

        for(i=0;i<12u;i++){
            if(r->ledger.used.v[i]>r->ledger.limit.v[i])
                return CT_INVARIANT;

            next.remaining[i]=
                r->ledger.limit.v[i]-r->ledger.used.v[i];
        }
    }

    /*
     * Conservative initial eligibility:
     * mode transitions occur only between turns.
     * REFINE remains unavailable until a concrete
     * refinement operation has been qualified.
     */
    if(!next.transaction&&!next.turn_open&&
       !next.poisoned&&
       next.admission_revision!=UINT64_MAX){
        next.eligible_modes|=
            CT_GOVERNOR_MODE_OBSERVE|
            CT_GOVERNOR_MODE_CONSERVE;
    }

    *out=next;
    return 0;
}


/*
 * Compare semantic fields rather than object padding.
 * All observation fields are owner-derived.
 */
static int ct_governor_observation_equal(
    const ct_governor_observation *a,
    const ct_governor_observation *b)
{
    return
        !memcmp(a->coordinate.session.session,
                b->coordinate.session.session,32)&&
        a->coordinate.session.instance==
            b->coordinate.session.instance&&
        a->coordinate.session.generation==
            b->coordinate.session.generation&&
        !memcmp(a->coordinate.session.state_root,
                b->coordinate.session.state_root,32)&&
        a->coordinate.store_instance==
            b->coordinate.store_instance&&
        a->coordinate.revision==
            b->coordinate.revision&&
        a->admission_revision==b->admission_revision&&
        a->transaction==b->transaction&&
        !memcmp(a->remaining,b->remaining,
                sizeof a->remaining)&&
        a->abi==b->abi&&
        a->mode==b->mode&&
        a->turn_open==b->turn_open&&
        a->poisoned==b->poisoned&&
        a->eligible_modes==b->eligible_modes&&
        a->reserved==b->reserved;
}

int ct_governor_admit_mode(
    ct_runtime *r,
    const ct_governor_observation *observed,
    uint32_t requested_mode)
{
    ct_governor_observation actual;
    ct_commit_admission_context ctx;
    hecs_native_request request;
    hecs_funnel_status admission;
    uint32_t eligibility;
    int rc;

    if(!r||!observed)return CT_INVALID;

    switch(requested_mode){
        case HECS_FUNNEL_HOLD:
            eligibility=CT_GOVERNOR_MODE_HOLD;
            break;
        case HECS_FUNNEL_OBSERVE:
            eligibility=CT_GOVERNOR_MODE_OBSERVE;
            break;
        case HECS_FUNNEL_REFINE:
            eligibility=CT_GOVERNOR_MODE_REFINE;
            break;
        case HECS_FUNNEL_CONSERVE:
            eligibility=CT_GOVERNOR_MODE_CONSERVE;
            break;
        default:
            return CT_INVALID;
    }

    if(observed->abi!=CT_GOVERNOR_ABI||
       observed->reserved)
        return CT_INVALID;

    rc=ct_governor_observe(r,&actual);
    if(rc)return rc;

    if(!ct_governor_observation_equal(
        observed,&actual))
        return CT_STALE;

    /*
     * HOLD is abstention, never a request to
     * overwrite the current operational mode.
     */
    if(requested_mode==HECS_FUNNEL_HOLD)
        return 0;

    if(actual.transaction||actual.turn_open||
       actual.poisoned)
        return CT_BUSY;

    if(actual.admission_revision==UINT64_MAX)
        return CT_INVARIANT;

    if(!(actual.eligible_modes&eligibility))
        return CT_AUTHORITY;

    if(actual.mode==requested_mode)
        return 0;

    /*
     * Preserve the original observation. Do not
     * restamp a proposal with a newer revision.
     */
    memset(&request,0,sizeof request);

    memcpy(&request.coordinate,
           &observed->coordinate,
           sizeof request.coordinate);

    request.admission_revision=
        observed->admission_revision;

    request.transaction=observed->transaction;
    request.operation=HECS_NATIVE_MODE;
    request.mode=requested_mode;

    ctx.runtime=r;
    ctx.receipt=NULL;
    ctx.result=0;

    admission=hecs_native_admit(
        &r->admission,
        &ctx,
        ct_commit_admission_sample,
        NULL,
        &request
    );

    if(admission==HECS_FUNNEL_OK)return 0;
    if(ctx.result)return ctx.result;

    switch(admission){
        case HECS_FUNNEL_STALE:
            return CT_STALE;
        case HECS_FUNNEL_EXHAUSTED:
            return CT_INVARIANT;
        case HECS_FUNNEL_OWNER_FAILED:
            return CT_AUTHORITY;
        default:
            return CT_INVALID;
    }
}

/* Supported deterministic monodromy observation. */
#include "../GPTMonodromy/integration/owner.inc"

/* M2C: snapshot-bound, read-only geometric queries.
 * No topology duplication, enrollment or numerical mutation.
 */
static int gm_query_guard(
    const ct_runtime *r,const eve_coordinate *snapshot
){
    if(!r||!snapshot)return CT_INVALID;
    if(r->failed)return CT_POISONED;
    if(r->token||r->admission.busy)return CT_BUSY;

    int rc=current(r,snapshot);
    if(rc)return rc;

    return tb_charge(
        r,(ct_turn_budget){.v={[TB_READS]=1}}
    );
}

typedef struct {
    uint32_t code,vertex;
    int32_t x,y;
    uint32_t count;
    uint32_t neighbors[6];
    uint32_t arcs[6];
} gm_vertex_view;

/* Complete one-hop observation. No partial output on refusal. */
int gm_vertex_observe(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t code,gm_vertex_view *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    gm_vertex_view next={0};
    next.code=code;

    rc=gd_resolve_code(r->index,code,&next.vertex);
    if(rc)return CT_INVALID;

    rc=gd_coordinate(GD_DEPTH,code,&next.x,&next.y);
    if(rc)return CT_INVALID;

    rc=gd_neighbors(
        r->index,next.vertex,next.neighbors,&next.count
    );
    if(rc||next.count>6)return CT_INVALID;

    for(uint32_t i=0;i<next.count;i++){
        rc=gd_arc_id(
            r->index,next.vertex,next.neighbors[i],&next.arcs[i]
        );
        if(rc)return CT_INVALID;
    }

    *out=next;
    return 0;
}

int gm_code_of(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t vertex,uint32_t *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    uint32_t next;
    if(gd_vertex_code(r->index,vertex,&next))return CT_INVALID;

    *out=next;
    return 0;
}

typedef struct {
    uint32_t source,destination;
} gm_arc_view;

int gm_arc_observe(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t arc,gm_arc_view *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    gm_arc_view next={0};

    if(gd_arc_endpoints(
        r->index,arc,&next.source,&next.destination
    ))return CT_INVALID;

    *out=next;
    return 0;
}

int gm_prefix_population(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t depth,uint32_t code,uint32_t *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    uint32_t next;
    if(gd_prefix_count(r->index,depth,code,&next))
        return CT_INVALID;

    *out=next;
    return 0;
}

int gm_resident_locator(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t code,eve_locator *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    cb_view view=ct_live_view(r);
    eve_locator next;

    rc=cb_locator(&view,code,&next);
    if(rc)return rc;

    rc=cb_validate(&view,&next);
    if(rc)return rc;

    *out=next;
    return 0;
}

/* M2C bounded candidate discovery.
 * Prefix grouping is independent of physical adjacency.
 * Candidate discovery does not grant execution authority.
 */
enum { GM_PREFIX_CAP=64, GM_NEIGHBOR_CAP=6 };

typedef struct {
    uint32_t count;
    uint32_t population;
    uint32_t next_offset;
    uint32_t vertices[GM_PREFIX_CAP];
} gm_prefix_view;

int gm_prefix_page(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t depth,uint32_t code,
    uint32_t offset,uint32_t limit,gm_prefix_view *out
){
    if(!out||!limit||limit>GM_PREFIX_CAP)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    gm_prefix_view next={0};

    if(gd_prefix_count(
        r->index,depth,code,&next.population
    ))return CT_INVALID;

    if(offset>next.population)return CT_INVALID;

    uint32_t remaining=next.population-offset;
    uint32_t n=remaining<limit?remaining:limit;

    if(n){
        rc=tb_charge(
            r,(ct_turn_budget){.v={[TB_READS]=n}}
        );
        if(rc)return rc;

        rc=gd_prefix_page(
            r->index,depth,code,offset,n,
            next.vertices,&next.count
        );

        if(rc||next.count!=n)return CT_INVARIANT;
    }

    next.next_offset=offset+next.count;

    *out=next;
    return 0;
}

typedef struct {
    uint32_t code,vertex,arc,reserved;
    eve_locator locator;
} gm_resident_candidate;

typedef struct {
    uint32_t count;
    uint32_t examined;
    gm_resident_candidate candidates[GM_NEIGHBOR_CAP];
} gm_neighbor_view;

/* An absent physical/adaptive pair is ordinary nonresidency.
 * A mismatched pair is an invariant failure.
 */
static int gm_residency(
    const cb_view *view,uint32_t vertex,uint32_t *resident
){
    gds_handle state;
    cgp_handle cell;

    int gs=gds_handle_of(view->state,vertex,&state);
    int cs=cgp_handle_of(view->pool,vertex,&cell);

    if(gs==GDS_OK&&cs==CGR_OK){
        *resident=1;
        return 0;
    }

    if(gs==GDS_OK||cs==CGR_OK)return CT_INVARIANT;

    if(gs!=GDS_NONRESIDENT||cs!=CGR_STATE)
        return CT_INVARIANT;

    *resident=0;
    return 0;
}

int gm_resident_neighbors(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t code,gm_neighbor_view *out
){
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    uint32_t origin,neighbors[GM_NEIGHBOR_CAP],count=0;

    if(gd_resolve_code(r->index,code,&origin))
        return CT_INVALID;

    if(gd_neighbors(r->index,origin,neighbors,&count)
       ||count>GM_NEIGHBOR_CAP)
        return CT_INVARIANT;

    rc=tb_charge(
        r,(ct_turn_budget){
            .v={[TB_READS]=count,[TB_ARCS]=count}
        }
    );
    if(rc)return rc;

    gm_neighbor_view next={0};
    cb_view view=ct_live_view(r);

    for(uint32_t i=0;i<count;i++){
        uint32_t resident=0;
        uint32_t vertex=neighbors[i];

        rc=gm_residency(&view,vertex,&resident);
        if(rc)return rc;

        next.examined++;

        if(!resident)continue;

        gm_resident_candidate candidate={0};
        candidate.vertex=vertex;

        if(gd_vertex_code(
            r->index,vertex,&candidate.code
        ))return CT_INVARIANT;

        if(gd_arc_id(
            r->index,origin,vertex,&candidate.arc
        ))return CT_INVARIANT;

        rc=cb_locator(
            &view,candidate.code,&candidate.locator
        );
        if(rc)return rc;

        rc=cb_validate(&view,&candidate.locator);
        if(rc)return rc;

        next.candidates[next.count++]=candidate;
    }

    *out=next;
    return 0;
}

/* Qualified intrinsic Geodome anchor routing. */
#include "../GPTMonodromy/src/gm_anchor.inc"

static int gm_anchor_owner_status(int rc)
{
    switch(rc){
        case GM_OK:return 0;
        case GM_INVALID:return CT_INVALID;
        case GM_GEOMETRY:
        case GM_STALLED:return CT_INVARIANT;
        default:return CT_INVARIANT;
    }
}

int gm_owner_anchor_descriptor(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t code,int8_t out[GM_AXES])
{
    if(!out)return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    uint32_t vertex;

    rc=gd_resolve_code(r->index,code,&vertex);
    if(rc)return CT_INVALID;

    rc=tb_charge(r,(ct_turn_budget){
        .v={[TB_READS]=7}
    });

    if(rc)return rc;

    return gm_anchor_owner_status(
        gm_anchor_descriptor(r->index,vertex,out));
}

int gm_owner_anchor_word(
    const ct_runtime *r,const eve_coordinate *snapshot,
    uint32_t origin_code,uint32_t axis,
    uint32_t polarity,uint32_t budget,
    gm_anchor_route *out)
{
    if(!out||axis>=GM_AXES||polarity>=2||
       budget>GM_WORD_CAP)
        return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    uint32_t origin;

    rc=gd_resolve_code(r->index,origin_code,&origin);
    if(rc)return CT_INVALID;

    /* Conservative reservation before geometric work.
       Includes target XYZ, current XYZ, neighborhood,
       and up to six neighboring XYZ evaluations. */
    rc=tb_charge(r,(ct_turn_budget){
        .v={
            [TB_READS]=1u+8u*(uint64_t)budget,
            [TB_ARCS]=budget
        }
    });

    if(rc)return rc;

    return gm_anchor_owner_status(
        gm_anchor_word(
            r->index,origin,axis,polarity,budget,out));
}

/*
 * Resolve a bounded physical word against the
 * authoritative owner snapshot.
 *
 * Geometry-only observation:
 * no implicit residency, enrollment, evidence
 * admission, numerical read or state mutation.
 *
 * Fuel is reserved before traversal. The caller
 * supplies a readable bounded arc array.
 */
int gm_owner_resolve_word(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const m0_request *word,
    m0_route *out)
{
    if(!word || !out ||
       word->abi!=M0_ABI ||
       word->profile!=M0_M ||
       word->sheet>=3 ||
       word->length>M0_CAP ||
       (word->length!=0 && !word->arcs))
        return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);
    if(rc)return rc;

    rc=tb_charge(r,(ct_turn_budget){
        .v={
            [TB_READS]=2,
            [TB_ARCS]=word->length
        }
    });

    if(rc)return rc;

    m0_route next;

    rc=m0_resolve(r->index,word,&next);
    if(rc)return CT_INVALID;

    *out=next;
    return 0;
}

int gm_governor_validate_snapshot(
    const ct_runtime *r,
    const eve_coordinate *snapshot)
{
    return gm_query_guard(r,snapshot);
}

#include "../GPTMonodromy/src/gm_search.inc"

/*
 * Bounded advisory geometry search.
 *
 * The caller owns scratch and output.
 * No CGC enrollment or committed-state mutation.
 *
 * Fuel is reserved conservatively before search.
 * No refund or admission-revision mutation.
 */
static int gm_search_charge(
    void *context,uint64_t reads,uint64_t arcs)
{
    const ct_runtime *r=context;

    return tb_charge(r,(ct_turn_budget){
        .v={
            [TB_READS]=reads,
            [TB_ARCS]=arcs
        }
    });
}

int gm_owner_search(
    const ct_runtime *r,
    const eve_coordinate *snapshot,
    const gms_request *q,
    gms_workspace *workspace,
    gms_result *out)
{
    if(!r||!snapshot||!q||!workspace||!out||
       q->initial_sheet>=3||
       q->required_op>=6||
       q->max_depth>M0_CAP||
       q->max_states==0||
       q->max_states>GMS_CAP||
       q->max_arcs>6u*GMS_CAP)
        return CT_INVALID;

    int rc=gm_query_guard(r,snapshot);

    if(rc)return rc;

    rc=gms_search_metered(
        r->index,q,workspace,out,
        gm_search_charge,(void *)r
    );

    switch(rc){
        case GMS_OK:return 0;
        case GMS_INVALID:return CT_INVALID;
        case GMS_INVARIANT:return CT_INVARIANT;
        default:return rc;
    }
}


#include "../GPTMonodromy/include/gm_intervention.h"

/*
 * Explicit caller-authorized local row refinement.
 *
 * The supplied word is advisory. RuntimeCore
 * independently resolves the route, committed
 * evidence, resident locator and numerical effect.
 *
 * Success stages one row and returns a token.
 * Publication remains exclusively ct_commit.
 */

typedef struct {
    ct_runtime *runtime;
    gds_handle handle;
    double row[3];
    uint64_t token;
    int result;
} ct_refinement_admission_context;

static int ct_refinement_admission_sample(
    void *owner,
    hecs_native_coordinate *coordinate,
    uint64_t *transaction)
{
    ct_refinement_admission_context *ctx=owner;
    eve_coordinate current;

    ctx->result=ct_coordinate(
        ctx->runtime,&current
    );

    if(ctx->result)return 1;

    memcpy(
        coordinate,&current,sizeof(current)
    );

    *transaction=ctx->runtime->token;

    return 0;
}

static int ct_refinement_admission_apply(
    void *owner,
    const hecs_native_request *request)
{
    ct_refinement_admission_context *ctx=owner;
    ct_runtime *r=ctx->runtime;

    if(request->operation!=
           HECS_NATIVE_LOCAL_REFINEMENT||
       request->mode!=0||
       request->transaction!=0){
        ctx->result=CT_INVALID;
        return 1;
    }

    eve_coordinate coordinate;

    memcpy(
        &coordinate,
        &request->coordinate,
        sizeof coordinate
    );

    uint64_t token=0;

    int rc=ct_begin(
        r,&coordinate,&token
    );

    if(rc){
        ctx->result=rc;
        return 1;
    }

    if(!ct_gds_compact_begin(
           &r->gds_overlay,
           r->state,
           r->gds_workspace)){
        rc=CT_INVARIANT;
        goto rollback;
    }

    rc=ct_gds_compact_write(
        &r->gds_overlay,
        &ctx->handle,
        ctx->row,
        1u,3u
    );

    if(rc)goto rollback;

    if(ct_gds_compact_dirty(
           &r->gds_overlay)!=1u||
       !ct_gds_compact_publish_ready(
           &r->gds_overlay)){
        rc=CT_INVARIANT;
        goto rollback;
    }

    ct_operation_mode_set(r,5u);

    ctx->token=token;
    ctx->result=0;

    return 0;

rollback:
    {
        int aborted=ct_abort(r,token);

        ctx->result=aborted?
            poison(r,aborted):rc;

        return 1;
    }
}

int gm_owner_begin_refinement(
    ct_runtime *r,
    const ct_governor_observation *authority,
    const eve_key *key,
    const eve_locator *expected,
    const m0_request *word,
    uint32_t expected_op,
    double min_improvement,
    uint64_t *out)
{
    if(!r||!authority||!key||!expected||
       !word||!out||
       word->abi!=1u||
       word->profile!=3u||
       word->sheet>=3u||
       !word->length||
       word->length>512u||
       !word->arcs||
       expected_op==0u||
       expected_op>=6u||
       !isfinite(min_improvement)||
       min_improvement<0.0)
        return CT_INVALID;

    ct_governor_observation actual;

    int rc=ct_governor_observe(r,&actual);

    if(rc)return rc;

    /*
     * Authorization must match the complete
     * original observation, including fuel.
     */
    if(!ct_governor_observation_equal(
           authority,&actual))
        return CT_STALE;

    if(actual.transaction||
       actual.poisoned||
       !actual.turn_open)
        return CT_AUTHORITY;

    if(actual.admission_revision>=UINT64_MAX-2u)
        return CT_INVARIANT;

    /*
     * Resolve before opening a transaction.
     * Preserve the existing read-only guard.
     */
    rc=gm_query_guard(
        r,&actual.coordinate
    );

    if(rc)return rc;

    m0_view observed;

    rc=m0_owner_read(
        r,&actual.coordinate,
        expected,key,word,&observed
    );

    if(rc)return rc;

    /*
     * This effect is local: closed physical
     * word, nonidentity accumulated operation.
     */
    if(observed.route.code!=word->code||
       observed.route.op!=expected_op)
        return CT_AUTHORITY;

    double row[3];
    double slow[CGR_PARAMS];
    double fast[CGR_PARAMS];

    eve_locator locator;

    rc=ct_read(
        r,&actual.coordinate,
        observed.route.code,
        row,3,slow,fast,&locator
    );

    if(rc)return rc;

    if(memcmp(row,observed.row,sizeof row))
        return CT_INVARIANT;

    /*
     * Bound all three numerical evaluations and
     * reserve the single-row execution panel.
     *
     * No change to existing budget ceilings.
     */
    rc=tb_charge(
        r,(ct_turn_budget){.v={
            [TB_READS]=3,
            [TB_PANEL]=1
        }}
    );

    if(rc)return rc;

    gmi_prediction baseline;
    gmi_prediction candidate;

    rc=gmi_evaluate(
        slow,row,0u,&baseline
    );

    if(rc!=GMI_OK)return CT_INVARIANT;

    rc=gmi_evaluate(
        slow,row,expected_op,&candidate
    );

    if(rc!=GMI_OK)return CT_INVARIANT;

    if(!gmi_row_nonexpanding(
        row,candidate.prediction))
        return CT_AUTHORITY;

    if(!(baseline.energy-candidate.energy>
         min_improvement))
        return CT_AUTHORITY;

    /*
     * Revalidate prospective descent independently of
     * the governor's advisory numerical selection.
     * This occurs before opening a mutation transaction.
     */
    double prospective;

    rc=gmi_prospective_energy(
        slow,&candidate,&prospective
    );

    if(rc==GMI_NONFINITE)return CT_AUTHORITY;
    if(rc!=GMI_OK)return CT_INVARIANT;

    if(!(baseline.energy-prospective>
         min_improvement))
        return CT_AUTHORITY;


    gds_handle handle;

    rc=gds_handle_of(
        r->state,
        observed.route.vertex,
        &handle
    );

    if(rc)return rc;

    if(r->gds_overlay.ready||
       r->gds_enrollment.ready||
       r->enrollment_overlay.ready||
       r->cell_overlay.ready)
        return CT_INVARIANT;


    /*
     * Preserve original caller authority.
     * Do not refresh the revision after
     * numerical evaluation.
     *
     * The owner has already validated the
     * complete observation and reserved fuel.
     */
    hecs_native_request request;

    memset(&request,0,sizeof request);

    memcpy(
        &request.coordinate,
        &authority->coordinate,
        sizeof request.coordinate
    );

    request.admission_revision=
        authority->admission_revision;

    request.transaction=
        authority->transaction;

    request.operation=
        HECS_NATIVE_LOCAL_REFINEMENT;

    request.mode=0;

    ct_refinement_admission_context ctx;

    memset(&ctx,0,sizeof ctx);

    ctx.runtime=r;
    ctx.handle=handle;

    memcpy(
        ctx.row,
        candidate.prediction,
        sizeof ctx.row
    );

    hecs_funnel_status admission=
        hecs_native_admit(
            &r->admission,
            &ctx,
            ct_refinement_admission_sample,
            ct_refinement_admission_apply,
            &request
        );

    if(admission==HECS_FUNNEL_OK){
        *out=ctx.token;
        return 0;
    }

    if(ctx.result)
        return ctx.result;

    switch(admission){
        case HECS_FUNNEL_STALE:
            return CT_STALE;

        case HECS_FUNNEL_EXHAUSTED:
            return CT_INVARIANT;

        case HECS_FUNNEL_OWNER_FAILED:
            return CT_AUTHORITY;

        default:
            return CT_INVALID;
    }
}


enum { GM_PROPAGATION_PANEL_CAP = 64 };

typedef struct {
    ct_runtime *runtime;
    uint32_t codes[GM_PROPAGATION_PANEL_CAP];
    uint32_t arcs[GM_PROPAGATION_PANEL_CAP-1];
    uint32_t count;
    uint32_t seed;
    uint32_t mode;
    uint32_t transformed;
    uint32_t ordered;
    gsc_limits limits;
    uint64_t token;
    gsc_stats stats;
    int result;
} ct_propagation_admission_context;

static int ct_propagation_admission_sample(
    void *owner,
    hecs_native_coordinate *coordinate,
    uint64_t *transaction
){
    ct_propagation_admission_context *ctx=owner;
    eve_coordinate current;

    ctx->result=ct_coordinate(
        ctx->runtime,&current
    );

    if(ctx->result)return 1;

    memcpy(coordinate,&current,sizeof current);

    *transaction=ctx->runtime->token;

    return 0;
}


static int ct_execute_ordered_word(
    ct_runtime *r,
    uint64_t token,
    const uint32_t *codes,
    uint32_t count,
    const uint32_t *arcs,
    gsc_limits limits,
    uint32_t mode,
    gsc_stats *out
){
    if(!r||!codes||!arcs||!out||
       count<2u||
       count>GM_PROPAGATION_PANEL_CAP||
       mode>1u)
        return CT_INVALID;

    int rc=active(r,token);

    if(rc)
        return rc;

    if(r->mode!=0u||
       r->enrollment_overlay.ready||
       r->gds_overlay.ready||
       r->cell_overlay.ready)
        return poison(r,CT_MODE);

    const uint32_t length=count-1u;

    /*
     * Occurrence order is independent of
     * the number of unique resident cells.
     */
    uint32_t vertices[GM_PROPAGATION_PANEL_CAP];
    gds_handle handles[GM_PROPAGATION_PANEL_CAP];

    uint32_t unique=0u;

    for(uint32_t i=0;i<count;i++){

        rc=gd_resolve_code(
            r->index,codes[i],&vertices[i]
        );

        if(rc)
            return poison(r,rc);

        rc=gds_handle_of(
            r->state,vertices[i],&handles[i]
        );

        if(rc)
            return poison(r,rc);

        uint32_t first=1u;

        for(uint32_t j=0;j<i;j++){

            if(vertices[j]==vertices[i]){
                first=0u;
                break;
            }
        }

        unique+=first;
    }

    /*
     * max_rounds bounds the number of ordered
     * edge applications, not scheduler rounds.
     */
    if(unique>limits.max_active||
       length>limits.max_rounds||
       length>limits.max_visits)
        return poison(r,CT_FUEL);

    /*
     * Charge the entire finite execution before
     * modifying the private numerical overlay.
     *
     * The owner admission already meters
     * geometric and evidence validation.
     */
    rc=tb_charge(r,(ct_turn_budget){.v={
        [TB_PANEL]=unique,
        [TB_ARCS]=length,
        [TB_SEEDS]=1u,
        [TB_ROUNDS]=length,
        [TB_VISITS]=length,
        [TB_ACTIVE_ROUNDS]=2u*length
    }});

    if(rc)
        return poison(r,rc);

    if(!ct_gds_compact_begin(
        &r->gds_overlay,
        r->state,
        r->gds_workspace
    ))
        return poison(r,CT_INVARIANT);

    cb_view v=ct_stage_view(r);
    ct_transport_context ctx={
        v.pool,mode,
        &r->cell_overlay,
        1u
    };

    for(uint32_t i=0;i<length;i++){

        double source[3];
        double old[3];
        double message[3];
        double next[3];

        rc=ct_gds_compact_read(
            &r->gds_overlay,
            &handles[i],
            source,3u
        );

        if(rc)
            return poison(r,rc);

        rc=ct_gds_compact_read(
            &r->gds_overlay,
            &handles[i+1u],
            old,3u
        );

        if(rc)
            return poison(r,rc);

        rc=ct_message(
            &ctx,arcs[i],
            vertices[i],
            vertices[i+1u],
            source,3u,message
        );

        if(rc)
            return poison(r,rc);

        /*
         * A single incoming message uses the
         * existing arithmetic-mean inbox rule.
         */
        for(uint32_t j=0;j<3u;j++){

            double sum=0.0;
            sum+=message[j];
            next[j]=sum/1.0;
        }

        rc=ct_gds_compact_write(
            &r->gds_overlay,
            &handles[i+1u],
            next,1u,3u
        );

        if(rc)
            return poison(r,rc);

        (void)old;
    }

    /*
     * Reuse the established propagation mode
     * and authoritative publication pathway.
     */
    r->mode=3u;

    gsc_stats result={0};

    result.rounds=length;
    result.visits=length;
    result.enrolled=unique;
    result.arcs=length;

    *out=result;

    return 0;
}

static int ct_propagation_admission_apply(
    void *owner,
    const hecs_native_request *request
){
    ct_propagation_admission_context *ctx=owner;
    ct_runtime *r=ctx->runtime;

    if(request->operation!=HECS_NATIVE_PROPAGATION||
       request->mode!=0u||
       request->transaction!=0u){
        ctx->result=CT_INVALID;
        return 1;
    }

    eve_coordinate coordinate;

    memcpy(
        &coordinate,
        &request->coordinate,
        sizeof coordinate
    );

    uint64_t token=0;

    int rc=ct_begin(r,&coordinate,&token);

    if(rc){
        ctx->result=rc;
        return 1;
    }


    if(ctx->ordered){

        rc=ct_execute_ordered_word(
            r,token,
            ctx->codes,ctx->count,
            ctx->arcs,
            ctx->limits,ctx->mode,
            &ctx->stats
        );

    }else{

        rc=ct_propagate_impl(
        r,token,
        ctx->codes,ctx->count,
        ctx->arcs,ctx->count-1u,
        &ctx->seed,1u,
        ctx->limits,ctx->mode,
        ctx->transformed,&ctx->stats
    );
    }


    if(rc){
        int aborted=ct_abort(r,token);

        ctx->result=aborted?
            poison(r,aborted):rc;

        return 1;
    }

    ctx->token=token;
    ctx->result=0;

    return 0;
}

static int gm_owner_begin_word_impl(
    ct_runtime *r,
    const ct_governor_observation *authority,
    const uint32_t *codes,
    uint32_t count,
    const uint32_t *arcs,
    uint32_t arc_count,
    uint32_t seed,
    gsc_limits limits,
    uint32_t mode,
    uint32_t transformed,
    uint32_t expected_op,
    const eve_key *keys,
    const eve_locator *locators,
    uint32_t initial_sheet,
    uint32_t ordered,
    uint64_t *token_out,
    gsc_stats *stats_out
){
    if(!r||!authority||!codes||!arcs||
       !token_out||!stats_out||
       count<2u||
       count>GM_PROPAGATION_PANEL_CAP||
       arc_count!=count-1u||
       mode>1u||
       transformed>1u||
       expected_op>=6u||ordered>1u||
       !keys||!locators||initial_sheet>=3u)
        return CT_INVALID;

    ct_governor_observation actual;

    int rc=ct_governor_observe(r,&actual);

    if(rc)return rc;

    if(!ct_governor_observation_equal(
        authority,&actual
    ))
        return CT_STALE;

    if(actual.transaction||
       actual.poisoned||
       !actual.turn_open)
        return CT_AUTHORITY;

    if(actual.admission_revision>=UINT64_MAX-2u)
        return CT_INVARIANT;

    ct_propagation_admission_context ctx;

    memset(&ctx,0,sizeof ctx);

    ctx.runtime=r;
    ctx.count=count;
    ctx.seed=seed;
    ctx.mode=mode;
    ctx.transformed=transformed;
    ctx.ordered=ordered;
    ctx.limits=limits;

    memcpy(
        ctx.codes,codes,
        count*sizeof ctx.codes[0]
    );

    memcpy(
        ctx.arcs,arcs,
        arc_count*sizeof ctx.arcs[0]
    );

    if(ctx.seed!=ctx.codes[0])
        return CT_AUTHORITY;

    for(uint32_t i=0;i<count;i++){
        for(uint32_t j=0;j<i;j++){
            if(!ordered&&(ctx.codes[i]==ctx.codes[j]))
                return CT_AUTHORITY;
        }
    }

    unsigned accumulated=0u;

    for(uint32_t i=0;i<arc_count;i++){
        gm_arc_view arc;

        rc=gm_arc_observe(
            r,&actual.coordinate,
            ctx.arcs[i],&arc
        );

        if(rc)return rc;

        uint32_t source_code=0;
        uint32_t destination_code=0;

        rc=gm_code_of(
            r,&actual.coordinate,
            arc.source,&source_code
        );

        if(rc)return rc;

        rc=gm_code_of(
            r,&actual.coordinate,
            arc.destination,&destination_code
        );

        if(rc)return rc;

        if(source_code!=ctx.codes[i]||
           destination_code!=ctx.codes[i+1u])
            return CT_AUTHORITY;

        unsigned next=0u;

        unsigned op=m0_known_arc_label(
            ctx.arcs[i],
            arc.source,
            arc.destination
        );

        if(m0_then(accumulated,op,&next))
            return CT_INVARIANT;

        accumulated=next;
    }

    if(accumulated!=expected_op)
        return CT_AUTHORITY;


    {
        /*
         * The execution panel is already private.
         * Copy one evidence binding at a time.
         * Validate through the existing committed
         * monodromy owner interface.
         */
        for(uint32_t i=0;i<ctx.count;i++){
            eve_key key=keys[i];
            eve_locator locator=locators[i];

            m0_request local={
                .abi=1u,
                .profile=3u,
                .code=ctx.codes[i],
                .sheet=initial_sheet,
                .length=0u,
                .arcs=NULL
            };

            m0_view observed;

            rc=gm_query_guard(
                r,&actual.coordinate
            );

            if(rc)return rc;

            rc=gm_owner_validate_evidence(
                r,&actual.coordinate,
                &locator,&key,
                &local,&observed
            );

            if(rc)return rc;
        }
    }

    hecs_native_request request;

    memset(&request,0,sizeof request);

    memcpy(
        &request.coordinate,
        &authority->coordinate,
        sizeof request.coordinate
    );

    request.admission_revision=
        authority->admission_revision;

    request.transaction=
        authority->transaction;

    request.operation=HECS_NATIVE_PROPAGATION;
    request.mode=0u;

    hecs_funnel_status admission=
        hecs_native_admit(
            &r->admission,
            &ctx,
            ct_propagation_admission_sample,
            ct_propagation_admission_apply,
            &request
        );

    if(admission==HECS_FUNNEL_OK){
        *token_out=ctx.token;
        *stats_out=ctx.stats;
        return 0;
    }

    if(ctx.result)
        return ctx.result;

    switch(admission){
        case HECS_FUNNEL_STALE:
            return CT_STALE;
        case HECS_FUNNEL_EXHAUSTED:
            return CT_INVARIANT;
        case HECS_FUNNEL_OWNER_FAILED:
            return CT_AUTHORITY;
        default:
            return CT_INVALID;
    }
}

int gm_owner_begin_evidence_propagation(
    ct_runtime *r,
    const ct_governor_observation *authority,
    const uint32_t *codes,
    uint32_t count,
    const uint32_t *arcs,
    uint32_t arc_count,
    uint32_t seed,
    gsc_limits limits,
    uint32_t mode,
    uint32_t transformed,
    uint32_t expected_op,
    const eve_key *keys,
    const eve_locator *locators,
    uint32_t initial_sheet,
    uint64_t *token_out,
    gsc_stats *stats_out
){
    return gm_owner_begin_word_impl(
        r,authority,
        codes,count,
        arcs,arc_count,
        seed,limits,mode,
        transformed,expected_op,
        keys,locators,initial_sheet,
        0u,
        token_out,stats_out
    );
}

int gm_owner_begin_ordered_word(
    ct_runtime *r,
    const ct_governor_observation *authority,
    const uint32_t *codes,
    uint32_t count,
    const uint32_t *arcs,
    uint32_t arc_count,
    uint32_t seed,
    gsc_limits limits,
    uint32_t mode,
    uint32_t transformed,
    uint32_t expected_op,
    const eve_key *keys,
    const eve_locator *locators,
    uint32_t initial_sheet,
    uint64_t *token_out,
    gsc_stats *stats_out
){
    if(transformed!=1u)return CT_INVALID;
    return gm_owner_begin_word_impl(
        r,authority,
        codes,count,
        arcs,arc_count,
        seed,limits,mode,
        transformed,expected_op,
        keys,locators,initial_sheet,
        1u,
        token_out,stats_out
    );
}


/* Diagnostic inspection only. No mapping or payload authority. */
int ct_context_inspect(
    const ct_runtime *r,
    gdc_stats *out
){
    if(!r||!out||!r->context_directory)
        return CT_INVALID;

    if(r->failed)
        return CT_POISONED;

    if(r->token)
        return CT_BUSY;

    return gdc_inspect(r->context_directory,out);
}



typedef struct {
    eve_coordinate coordinate;
    gdc_mapping mapping;
} ct_context_mapping;

/*
 * Resolve an address under the current serialized owner.
 * The returned mapping is not a payload lease.
 */
int ct_context_resolve_mapping(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint32_t address,
    ct_context_mapping *out)
{
    ct_context_mapping next = {0};
    int rc;

    if(!r || !expected || !out)
        return CT_INVALID;

    if(address >= GDC_CAPACITY)
        return CT_INVALID;

    rc = gm_query_guard(r,expected);
    if(rc)
        return rc;

    rc = gdc_resolve_mapping(
        r->context_directory,
        address,
        &next.mapping
    );

    if(rc)
        return rc;

    next.coordinate = *expected;
    *out = next;
    return 0;
}

/*
 * Revalidate both owner coordinate and page generation.
 * No storage access or implicit page allocation.
 */
int ct_context_validate_mapping(
    ct_runtime *r,
    const ct_context_mapping *mapping)
{
    int rc;

    if(!r || !mapping)
        return CT_INVALID;

    rc = gm_query_guard(
        r,&mapping->coordinate
    );

    if(rc)
        return rc;

    return gdc_validate_mapping(
        r->context_directory,
        &mapping->mapping
    );
}


/*
 * RuntimeCore-owned volatile context.
 *
 * The component ceiling is installed once, before
 * Rust publishes the Persistent owner.
 *
 * Context byte-work has an explicit per-turn bound
 * independent of the existing numerical fuel ABI.
 */
#define CT_CONTEXT_TURN_BYTES ((size_t)1048576u)
#define CT_CONTEXT_RESIDENCY_LIMIT 309

typedef struct {
    size_t component_ceiling;
    size_t live_component;
    size_t backing_bytes;
    size_t metadata_bytes;
    size_t peak_component;
    size_t turn_bytes_used;
    size_t turn_bytes_limit;
} ct_context_residency;

static int ct_context_live(
    const ct_runtime *r,
    size_t *live,
    size_t *backing,
    size_t *metadata)
{
    gdc_stats s;
    size_t b=0,n=0;
    int rc;

    if(!r||!live||!backing||!metadata)
        return CT_INVALID;

    rc=gdc_inspect(r->context_directory,&s);
    if(rc)return rc;

    rc=gdc_owned_usage(r->context_directory,&b);
    if(rc)return rc;

    if(s.metadata_bytes>SIZE_MAX-r->payload)
        return CT_INVARIANT;

    n=r->payload+s.metadata_bytes;

    if(b>SIZE_MAX-n)
        return CT_INVARIANT;

    *live=n+b;
    *backing=b;
    *metadata=s.metadata_bytes;
    return 0;
}

int ct_context_install_ceiling(
    ct_runtime *r,size_t ceiling)
{
    size_t live,backing,metadata;
    int rc;

    if(!r||!ceiling)
        return CT_INVALID;

    if(r->failed)
        return CT_POISONED;

    if(r->token||r->ledger.open||r->admission.busy)
        return CT_BUSY;

    if(r->context_component_ceiling)
        return CT_AUTHORITY;

    rc=ct_context_live(r,&live,&backing,&metadata);
    if(rc)return rc;

    if(backing)
        return CT_INVARIANT;

    if(live>ceiling)
        return CT_CONTEXT_RESIDENCY_LIMIT;

    r->context_component_ceiling=ceiling;
    r->context_peak_component=live;
    return 0;
}

int ct_context_residency_read(
    const ct_runtime *r,
    ct_context_residency *out)
{
    ct_context_residency next={0};
    int rc;

    if(!r||!out)
        return CT_INVALID;

    if(r->failed)
        return CT_POISONED;

    if(r->token||r->admission.busy)
        return CT_BUSY;

    if(!r->context_component_ceiling)
        return CT_AUTHORITY;

    rc=ct_context_live(
        r,&next.live_component,
        &next.backing_bytes,
        &next.metadata_bytes
    );
    if(rc)return rc;

    next.component_ceiling=r->context_component_ceiling;
    next.peak_component=r->context_peak_component;
    next.turn_bytes_used=r->context_turn_bytes;
    next.turn_bytes_limit=CT_CONTEXT_TURN_BYTES;

    *out=next;
    return 0;
}

static int ct_context_guard(
    ct_runtime *r,
    const eve_coordinate *expected)
{
    if(!r||!expected)
        return CT_INVALID;

    if(r->failed)
        return CT_POISONED;

    if(r->token||r->admission.busy)
        return CT_BUSY;

    if(!r->context_component_ceiling)
        return CT_AUTHORITY;

    if(!r->ledger.open)
        return CT_FUEL;

    return current(r,expected);
}

static int ct_context_charge(
    ct_runtime *r,size_t bytes)
{
    int rc;

    if(r->context_turn_bytes>CT_CONTEXT_TURN_BYTES)
        return CT_INVARIANT;

    if(bytes>CT_CONTEXT_TURN_BYTES-r->context_turn_bytes)
        return CT_FUEL;

    rc=tb_charge(r,(ct_turn_budget){.v={[TB_READS]=1}});
    if(rc)return rc;

    r->context_turn_bytes+=bytes;
    return 0;
}

int ct_context_publish_owned(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint64_t expected_revision,
    uint32_t page,
    const void *bytes,
    size_t length)
{
    if(r && r->harp_authority.active)
        return CT_AUTHORITY;

    gdc_stats s;
    size_t live,backing,metadata,cost,required;
    int rc;

    if(!bytes)
        return CT_INVALID;

    rc=ct_context_guard(r,expected);
    if(rc)return rc;

    rc=gdc_inspect(r->context_directory,&s);
    if(rc)return rc;

    if(page>=s.logical_pages)
        return CT_INVALID;

    required=s.page_bytes;

    if(page==s.logical_pages-1u)
        required=GDC_CAPACITY-(size_t)page*s.page_bytes;

    if(length!=required)
        return CT_INVALID;

    if(s.revision!=expected_revision)
        return GDC_STALE;

    rc=ct_context_live(r,&live,&backing,&metadata);
    if(rc)return rc;

    rc=gdc_owned_prepare_cost(r->context_directory,page,&cost);
    if(rc)return rc;

    if(live>r->context_component_ceiling)
        return CT_INVARIANT;

    if(cost>r->context_component_ceiling-live)
        return CT_CONTEXT_RESIDENCY_LIMIT;

    rc=ct_context_charge(r,length);
    if(rc)return rc;

    rc=gdc_owned_publish(
        r->context_directory,page,bytes,length,
        expected_revision,
        r->context_component_ceiling-live
    );
    if(rc)return rc;

    if(live+cost>r->context_peak_component)
        r->context_peak_component=live+cost;

    return 0;
}

int ct_context_remove_owned(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint64_t expected_revision,
    uint32_t page)
{
    if(r && r->harp_authority.active)
        return CT_AUTHORITY;

    gdc_stats s;
    int rc=ct_context_guard(r,expected);
    if(rc)return rc;

    rc=gdc_inspect(r->context_directory,&s);
    if(rc)return rc;

    if(page>=s.logical_pages)
        return CT_INVALID;

    if(s.revision!=expected_revision)
        return GDC_STALE;

    rc=ct_context_charge(r,0);
    if(rc)return rc;

    return gdc_remove(
        r->context_directory,page,expected_revision
    );
}

int ct_context_copy_owned(
    ct_runtime *r,
    const ct_context_mapping *mapping,
    void *out,size_t length)
{
    int rc;

    if(!mapping||!out||!length)
        return CT_INVALID;

    rc=ct_context_guard(r,&mapping->coordinate);
    if(rc)return rc;

    rc=gdc_validate_mapping(
        r->context_directory,&mapping->mapping
    );
    if(rc)return rc;

    if(length>mapping->mapping.available)
        return GDC_RANGE;

    rc=ct_context_charge(r,length);
    if(rc)return rc;

    return gdc_owned_copy(
        r->context_directory,&mapping->mapping,out,length
    );
}


/*
 * M2I4B: owner-authorized atomic context publication.
 *
 * The input descriptor array and payloads are borrowed
 * synchronously. RuntimeCore retains no caller pointer.
 *
 * All directory, residency and byte-budget checks precede
 * allocation. Operation fuel is charged atomically for the
 * entire admitted batch.
 */

static int ct_context_apply_owned_internal(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint64_t expected_revision,
    const gdc_owned_change *changes,
    size_t count)
{
    gdc_owned_batch_cost plan;
    size_t live,backing,metadata;
    size_t admitted_peak;
    int rc;

    if(!r || !expected || (count && !changes))
        return CT_INVALID;

    rc=ct_context_guard(r,expected);

    if(rc)
        return rc;

    rc=gdc_owned_batch_plan(
        r->context_directory,
        changes,
        count,
        expected_revision,
        &plan);

    if(rc)
        return rc;

    if(!count)
        return 0;

    rc=ct_context_live(
        r,&live,&backing,&metadata);

    if(rc)
        return rc;

    if(live>r->context_component_ceiling ||
       plan.peak_extra_bytes>
           r->context_component_ceiling-live)
        return CT_CONTEXT_RESIDENCY_LIMIT;

    if(r->context_turn_bytes>CT_CONTEXT_TURN_BYTES ||
       plan.payload_prepare_bytes>
           CT_CONTEXT_TURN_BYTES-r->context_turn_bytes)
        return CT_FUEL;

    /*
     * gdc_owned_batch_plan has already enforced the
     * structural operation-count bound.
     *
     * Charge one operation per page, including retirements.
     * The ledger performs an all-or-nothing fuel charge.
     */

    rc=tb_charge(
        r,
        (ct_turn_budget){.v={[TB_READS]=count}});

    if(rc)
        return rc;

    r->context_turn_bytes+=plan.payload_prepare_bytes;

    admitted_peak=live+plan.peak_extra_bytes;

    rc=gdc_owned_apply(
        r->context_directory,
        changes,
        count,
        expected_revision,
        r->context_component_ceiling-live);

    if(!rc &&
       admitted_peak>r->context_peak_component)
        r->context_peak_component=admitted_peak;

    return rc;
}


/*
 * M2I5A: geometric context consumption.
 *
 * Geometry remains owned by RuntimeCore's canonical index.
 * A geometric address identifies a logical byte position;
 * it is not a physical pointer, owner capability, or lease.
 *
 * Each geometric operation requires a current owner
 * coordinate and an admitted turn.
 */

int ct_context_geometry_encode(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint32_t address,
    gdc_geometric_address *out)
{
    gdc_geometric_address next;
    int rc;

    if(!r || !expected || !out ||
       address>=GDC_CAPACITY)
        return CT_INVALID;

    rc=ct_context_guard(r,expected);
    if(rc)return rc;

    rc=tb_charge(r,(ct_turn_budget){
        .v={[TB_READS]=1}
    });
    if(rc)return rc;

    rc=gdc_geometry_encode(
        r->index,address,&next);

    if(rc)return CT_INVALID;

    *out=next;
    return 0;
}

int ct_context_geometry_decode(
    ct_runtime *r,
    const eve_coordinate *expected,
    const gdc_geometric_address *address,
    uint32_t *out)
{
    uint32_t next;
    int rc;

    if(!r || !expected || !address || !out)
        return CT_INVALID;

    rc=ct_context_guard(r,expected);
    if(rc)return rc;

    rc=tb_charge(r,(ct_turn_budget){
        .v={[TB_READS]=1}
    });
    if(rc)return rc;

    rc=gdc_geometry_decode(
        r->index,address,&next);

    if(rc)return CT_INVALID;

    *out=next;
    return 0;
}

int ct_context_geometry_mapping(
    ct_runtime *r,
    const eve_coordinate *expected,
    const gdc_geometric_address *address,
    ct_context_mapping *out)
{
    ct_context_mapping next={0};
    int rc;

    if(!r || !expected || !address || !out)
        return CT_INVALID;

    rc=ct_context_guard(r,expected);
    if(rc)return rc;

    /*
     * One geometric decode and one directory resolution.
     * Reserve both operations before executing either.
     */
    rc=tb_charge(r,(ct_turn_budget){
        .v={[TB_READS]=2}
    });
    if(rc)return rc;

    rc=gdc_geometry_resolve(
        r->index,
        r->context_directory,
        address,
        &next.mapping);

    if(rc)return rc;

    next.coordinate=*expected;
    *out=next;
    return 0;
}

/*
 * Fused geometric lookup and scoped byte readout.
 *
 * No mapping pointer escapes this operation. The existing
 * copy primitive enforces generation, owner and byte fuel.
 * Output remains untouched on all rejected operations.
 */

int ct_context_geometry_copy(
    ct_runtime *r,
    const eve_coordinate *expected,
    const gdc_geometric_address *address,
    void *out,
    size_t length)
{
    ct_context_mapping mapping;
    int rc;

    if(!out || !length)
        return CT_INVALID;

    rc=ct_context_geometry_mapping(
        r,expected,address,&mapping);

    if(rc)return rc;

    return ct_context_copy_owned(
        r,&mapping,out,length);
}


/*
 * Reserve bounded numerical selector work against the
 * existing owner ledger. No independent fuel store.
 */
int gm_owner_charge_selector_predictions(
    const ct_runtime *r,uint32_t units)
{
    if(!r||units<1u||units>11u||
       !(units&1u))
        return CT_INVALID;

    return tb_charge(
        r,(ct_turn_budget){.v={
            [TB_READS]=units
        }}
    );
}

#include "../FuryanLocusOracle/src/furyan_owner.inc"


/*
 * Internal HARP owner boundary.
 *
 * The expected coordinate is authenticated against
 * the existing coordinator before any synchronization.
 * No external coordinate becomes authoritative.
 */

int ct_harp_owner_sample(
    ct_runtime *r,
    const eve_coordinate *expected,
    hau_snapshot *out)
{
    if(!r || !expected || !out)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);
    if(rc)return rc;

    eve_coordinate actual;
    rc=ct_coordinate(r,&actual);
    if(rc)return rc;

    gdc_stats stats;
    rc=gdc_inspect(r->context_directory,&stats);
    if(rc)return rc;

    /*
     * Stage synchronization and snapshot generation
     * together. Refusal conserves both owner state
     * and caller output.
     */
    hau_state next=r->harp_authority;
    hau_snapshot snapshot;

    rc=hau_synchronize(
        &next,&actual,stats.revision);

    if(rc)return rc;

    rc=hau_sample(
        &next,&actual,stats.revision,&snapshot);

    if(rc)return rc;

    rc=tb_charge(
        r,(ct_turn_budget){.v={[TB_READS]=1}});

    if(rc)return rc;

    r->harp_authority=next;
    *out=snapshot;

    return 0;
}


/*
 * Public generic context mutation entry point.
 *
 * While HARP is active, only an authenticated
 * internal HARP operation may use the underlying
 * metered publication mechanism.
 */
int ct_context_apply_owned(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint64_t expected_revision,
    const gdc_owned_change *changes,
    size_t count)
{
    if(r && r->harp_authority.active)
        return CT_AUTHORITY;

    return ct_context_apply_owned_internal(
        r,expected,expected_revision,
        changes,count);
}

/*
 * Prepare activation from an empty physical directory.
 *
 * This helper is not an authority entry point.
 * The enclosing coordinator must authenticate
 * the coordinate and reserve operation fuel.
 *
 * No physical backing is allocated or published.
 */
static int ct_harp_prepare_activation(
    const hau_state *state,
    const eve_coordinate *actual,
    const gdc_stats *stats,
    uint32_t rolling,
    hau_state *out)
{
    if(!state || !actual || !stats || !out ||
       out==state)
        return CT_INVALID;

    if(state->active)
        return CT_BUSY;

    if(stats->page_bytes!=1024u ||
       stats->resident_pages!=0u)
        return CT_AUTHORITY;

    if(!rolling || rolling>HA_MAX_SLOTS)
        return CT_INVALID;

    if(!actual->store_instance ||
       !actual->session.instance)
        return CT_AUTHORITY;

    hau_state next=*state;

    int rc=hau_initialize(
        &next,actual,stats->revision,
        0,rolling,0,0);

    if(rc)return rc;

    *out=next;

    return 0;
}

/*
 * Activate an empty HARP layout under the existing
 * coordinator's authenticated context authority.
 *
 * The logical capacity is not a residency claim.
 * Physical backing must subsequently be admitted
 * through the owner-controlled provisioning path.
 */
int ct_harp_activate(
    ct_runtime *r,
    const eve_coordinate *expected,
    uint32_t rolling)
{
    if(!r || !expected)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);
    if(rc)return rc;

    eve_coordinate actual;
    rc=ct_coordinate(r,&actual);
    if(rc)return rc;

    gdc_stats stats;
    rc=gdc_inspect(r->context_directory,&stats);
    if(rc)return rc;

    hau_state next;

    rc=ct_harp_prepare_activation(
        &r->harp_authority,
        &actual,&stats,rolling,&next);

    if(rc)return rc;

    /*
     * Reuse the existing operation ledger.
     * Activation has no context payload charge.
     */
    /*
     * Recurrent preparation is read-only.
     * Both planes publish after owner admission.
     */
    if(rl_prepare_activate(
        &r->recurrent,&next.view)!=RL_OK)
        return CT_INVARIANT;

    rc=tb_charge(
        r,(ct_turn_budget){.v={[TB_READS]=1}});

    if(rc)return rc;

    r->harp_authority=next;
    rl_publish_activate(&r->recurrent,&next.view);

    return 0;
}

#include "harp/harp_page.c"

#include "harp/harp_packing.c"

#include "harp/harp_ingress_exec.c"

#include "harp/harp_coordinator_ingress.inc"

/* Authenticated bounded HARP consumption. */
#include "harp/harp_batch_exec.c"
#include "harp/harp_coordinator_consume.inc"

/*
 * Seal the currently published sequential prefix.
 *
 * The existing RuntimeCore owner serializes the
 * transition. No backing bytes are moved, allocated,
 * or published by this operation.
 */
int ct_harp_seal(
    ct_runtime *r,
    const eve_coordinate *expected,
    const hau_snapshot *snapshot,
    uint32_t pinned)
{
    if(!r || !expected || !snapshot)
        return CT_INVALID;

    int rc=ct_context_guard(r,expected);
    if(rc)return rc;

    eve_coordinate actual;

    rc=ct_coordinate(r,&actual);
    if(rc)return rc;

    gdc_stats stats;

    rc=gdc_inspect(
        r->context_directory,&stats);
    if(rc)return rc;

    if(stats.page_bytes!=1024u)
        return CT_INVARIANT;

    hau_state before=r->harp_authority;

    rc=hau_synchronize(
        &before,&actual,stats.revision);
    if(rc)return rc;

    hau_state next;

    rc=hau_prepare_seal(
        &before,&actual,stats.revision,
        snapshot,pinned,&next);
    if(rc)return rc;

    /*
     * A non-evicted construction must occupy
     * exactly the contiguous physical prefix.
     * This is a constant-time census check.
     */
    const uint64_t required=
        ((uint64_t)pinned+27u)/28u;

    if(stats.resident_pages!=required)
        return CT_INVARIANT;

    /*
     * Charge the authenticated descriptor
     * transition through the existing ledger.
     * No context byte-copy charge is required.
     */
    if(rl_prepare_sync(
        &r->recurrent,&next.view)!=RL_OK)
        return CT_INVARIANT;

    rc=ct_context_charge(r,0);
    if(rc)return rc;

    r->harp_authority=next;
    rl_publish_sync(&r->recurrent,&next.view);

    return 0;
}


#include "harp/harp_coordinator_retirement.inc"
