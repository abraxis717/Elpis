/* Private copy operations: source and destination are equal-capacity, allocated,
 * exclusively owned images of ONE logical object. Never use on independent
 * public objects. Only the committed image is externally observable. */
#ifndef CT_SHADOW_H
#define CT_SHADOW_H
#include "elpis/geodome_state.h"
#include "elpis/cgc_pool.h"
#include "cgc_cell_internal.h"
int ct_gds_copy(gds_state *dst,const gds_state *src);
int ct_cgp_copy(cgp_pool *dst,const cgp_pool *src);
#include "elpis/ecs_c_enrollment.h"
int ct_eve_rebind(eve_store *s,uint64_t token,const eve_locator *old,const eve_locator *next);

/*
 * Private single-cell overlay.
 *
 * The embedded cell is private speculative storage.
 * The committed pool remains authoritative.
 *
 * All operations require exclusive serialized ownership.
 */
typedef struct {
    cgp_handle handle;
    uint64_t revision;
    uint32_t ready;
    cgr_cell cell;
} ct_cell_overlay;

int ct_cell_materialize(
    const cgp_pool *live,
    const cgp_handle *handle,
    ct_cell_overlay *overlay);

cgr_status ct_cell_adapt(
    ct_cell_overlay *overlay,
    uint64_t observation,
    const double *x,
    const double *y);

cgr_status ct_cell_inspect(
    const ct_cell_overlay *overlay,
    cgr_info *out);

cgr_status ct_cell_query(
    const ct_cell_overlay *overlay,
    cgr_bank bank,
    const double *x,
    size_t rows,
    double *out);

int ct_cell_publish_ready(
    const cgp_pool *live,
    const ct_cell_overlay *overlay);

/*
 * Infallible publication after successful readiness
 * validation and authoritative evidence commit.
 *
 * Caller must preserve exclusive ownership and the
 * validated overlay until publication completes.
 */
void ct_cell_publish(
    cgp_pool *live,
    const ct_cell_overlay *overlay);

void ct_cell_discard(ct_cell_overlay *overlay);

size_t ct_cell_image_bytes(void);




/*
 * Private sparse GDS execution image.
 *
 * The scratch bank is not a standalone GDS state
 * while an overlay is active. Only these private
 * operations may access its repurposed storage.
 *
 * Serialized owner; no concurrent topology mutation.
 */
typedef struct {
    const gds_state *live;
    gds_state *scratch;
    uint64_t owner;
    uint64_t epoch;
    uint32_t ready;
} ct_gds_overlay;

int ct_gds_overlay_begin(
    ct_gds_overlay *,
    const gds_state *,
    gds_state *);

gds_status ct_gds_overlay_read(
    const ct_gds_overlay *,
    const gds_handle *,
    double *,
    uint32_t);

gds_status ct_gds_overlay_write(
    ct_gds_overlay *,
    const gds_handle *,
    const double *,
    uint32_t,
    uint32_t);

int ct_gds_overlay_publish_ready(
    const ct_gds_overlay *);

void ct_gds_overlay_publish(
    ct_gds_overlay *,
    gds_state *);

void ct_gds_overlay_discard(
    ct_gds_overlay *);

uint32_t ct_gds_overlay_dirty(
    const ct_gds_overlay *);


/*
 * Compact prospective CGC enrollment.
 *
 * Storage belongs to the serialized transaction owner.
 * No committed pool mutation occurs before publication.
 */
typedef struct {
    cgp_handle handle;
    double initial[CGR_PARAMS];
} ct_enrollment_entry;

typedef struct {
    ct_enrollment_entry *entries;
    const cgp_pool *live;
    uint64_t owner;
    uint64_t epoch;
    uint32_t capacity;
    uint32_t count;
    uint32_t resident;
    uint32_t ready;
} ct_enrollment_overlay;

int ct_enrollment_begin(
    ct_enrollment_overlay *o,
    const cgp_pool *live,
    ct_enrollment_entry *entries,
    uint32_t capacity);

cgr_status ct_enrollment_prepare(
    ct_enrollment_overlay *o,
    uint32_t key,
    const double *initial,
    cgp_handle *out);

cgr_status ct_enrollment_handle_of(
    const ct_enrollment_overlay *o,
    uint32_t key,
    cgp_handle *out);

int ct_enrollment_publish_ready(
    const ct_enrollment_overlay *o);

void ct_enrollment_publish(
    cgp_pool *live,
    const ct_enrollment_overlay *o);

void ct_enrollment_discard(
    ct_enrollment_overlay *o);

size_t ct_enrollment_entry_bytes(void);



/* Transaction-private prospective binder. */
#include "../../cognitive_binding/include/elpis/cognitive_binding.h"







/*
 * Independent numerical transaction workspace.
 * Owns numerical images and bookkeeping only.
 * Never owns topology or authoritative identity.
 *
 * One serialized owner; one active overlay per
 * workspace. No concurrent topology mutation.
 */

typedef struct ct_gds_workspace ct_gds_workspace;

typedef struct {
    const gds_state *live;
    ct_gds_workspace *scratch;
    uint64_t owner;
    uint64_t epoch;
    uint32_t ready;
} ct_gds_compact;

int ct_gds_workspace_plan(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    size_t *out);

gds_status ct_gds_workspace_create(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    ct_gds_workspace **out);

void ct_gds_workspace_destroy(
    ct_gds_workspace *);

int ct_gds_compact_begin(
    ct_gds_compact *,
    const gds_state *,
    ct_gds_workspace *);

gds_status ct_gds_compact_read(
    const ct_gds_compact *,
    const gds_handle *,
    double *,
    uint32_t);

gds_status ct_gds_compact_write(
    ct_gds_compact *,
    const gds_handle *,
    const double *,
    uint32_t,
    uint32_t);

int ct_gds_compact_publish_ready(
    const ct_gds_compact *);

void ct_gds_compact_publish(
    ct_gds_compact *,
    gds_state *);

void ct_gds_compact_discard(
    ct_gds_compact *);

uint32_t ct_gds_compact_dirty(
    const ct_gds_compact *);



/*
 * Prospective GDS enrollment.
 *
 * Borrows authoritative topology and free-slot
 * ordering. Owns only reservations and converted
 * initial numerical rows.
 *
 * Serialized owner. No topology mutation while
 * reservations are outstanding.
 */

typedef struct ct_gds_enrollment_workspace
    ct_gds_enrollment_workspace;

typedef struct {
    const gds_state *live;
    ct_gds_enrollment_workspace *scratch;
    uint64_t owner, epoch;
    uint32_t count, free_count, ready;
} ct_gds_enrollment;

int ct_gds_enrollment_plan(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    size_t *out);

gds_status ct_gds_enrollment_create(
    uint32_t width,
    gds_precision precision,
    uint32_t capacity,
    ct_gds_enrollment_workspace **out);

void ct_gds_enrollment_destroy(
    ct_gds_enrollment_workspace *);

int ct_gds_enrollment_begin(
    ct_gds_enrollment *,
    const gds_state *,
    ct_gds_enrollment_workspace *);

gds_status ct_gds_enrollment_prepare(
    ct_gds_enrollment *,
    uint32_t vertex,
    const double *row,
    uint32_t width,
    gds_handle *out);

gds_status ct_gds_enrollment_handle_of(
    const ct_gds_enrollment *,
    uint32_t vertex,
    gds_handle *out);

int ct_gds_enrollment_publish_ready(
    const ct_gds_enrollment *);

void ct_gds_enrollment_publish(
    ct_gds_enrollment *,
    gds_state *);

void ct_gds_enrollment_discard(
    ct_gds_enrollment *);

uint32_t ct_gds_enrollment_count(
    const ct_gds_enrollment *);


int ct_enrollment_locator(
    const cb_view *v,
    const ct_enrollment_overlay *o,
    const ct_gds_enrollment *gds,
    uint32_t code,
    eve_locator *out);
int ct_enrollment_admit(
    const cb_view *v,
    const ct_enrollment_overlay *o,
    const ct_gds_enrollment *gds,
    uint64_t tx,
    const eve_record *r,
    const eve_locator *l);

#endif
