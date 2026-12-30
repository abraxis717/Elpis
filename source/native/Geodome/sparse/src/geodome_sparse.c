/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_sparse.h>
#include <elpis/geodome_packed.h>
#include <elpis/geodome_procedural.h>
#include <elpis/geodome_edge_rank.h>

#include <stdlib.h>
#include <elpis/geodome_embedded.h>

/*
 * Alternative implementation of the opaque
 * canonical gd_index type.
 */
struct gd_index {
    gdp_index *address;
    gde_index *edges;
};

/*
 * Exact component accounting, including structure
 * alignment and the immutable procedural tables.
 */
typedef struct {
    uint32_t checkpoint[GDE_CHECKPOINTS];
    uint8_t count[GDE_COUNT_BYTES];
} sparse_edge_layout;

int ct_index_payload_plan(size_t *out)
{
    if (!out)
        return 0;

    *out=sizeof(gd_index)+
         GDP_IMAGE_BYTES+gdp_handle_bytes()+
         sizeof(sparse_edge_layout)+
         gdq_static_bytes();

    return 1;
}

static gd_status create_internal(
    const uint8_t *image,
    size_t bytes,
    int borrowed,
    gd_index **out)
{
    if (!image || !out ||
        bytes!=GDP_IMAGE_BYTES)
        return GD_RANGE;

    gd_index *g=calloc(1,sizeof(*g));

    if (!g)
        return GD_ALLOC;

    gd_status rc=borrowed ?
        gdp_borrow_v1(image,bytes,&g->address) :
        gdp_import_v1(image,bytes,&g->address);

    if (rc!=GD_OK)
        goto fail;

    rc=gde_create(&g->edges);

    if (rc!=GD_OK)
        goto fail;

    size_t planned;

    if (!ct_index_payload_plan(&planned) ||
        gd_payload_bytes(g)!=planned ||
        planned>1048576u) {
        rc=GD_INVARIANT;
        goto fail;
    }

    *out=g;

    return GD_OK;

fail:
    gd_destroy(g);

    return rc;
}

gd_status gdsparse_create(
    const uint8_t *image,
    size_t bytes,
    gd_index **out)
{
    return create_internal(image,bytes,0,out);
}

gd_status gd_create(gd_index **out)
{
    return create_internal(
        gd_embedded_image_v1(),
        gd_embedded_image_bytes(),
        1,out);
}

void gd_destroy(gd_index *g)
{
    if (g) {
        gdp_destroy(g->address);
        gde_destroy(g->edges);
        free(g);
    }
}

size_t gd_payload_bytes(const gd_index *g)
{
    if (!g)
        return 0;

    return sizeof(*g)+
           gdp_payload_bytes(g->address)+
           gde_payload_bytes(g->edges)+
           gdq_static_bytes();
}

gd_status gd_vertex_code(
    const gd_index *g,uint32_t v,uint32_t *c)
{
    if (!g)
        return GD_RANGE;

    return gdp_vertex_code(g->address,v,c);
}

gd_status gd_resolve_code(
    const gd_index *g,uint32_t c,uint32_t *v)
{
    if (!g)
        return GD_RANGE;

    return gdp_resolve_code(g->address,c,v);
}

gd_status gd_xyz(
    const gd_index *g,uint32_t v,double out[3])
{
    if (!g)
        return GD_RANGE;

    return gdq_xyz(v,out);
}

gd_status gd_face(
    const gd_index *g,uint32_t f,uint32_t out[3])
{
    if (!g)
        return GD_RANGE;

    return gdq_face(f,out);
}

gd_status gd_neighbors(
    const gd_index *g,uint32_t v,
    uint32_t out[6],uint32_t *n)
{
    if (!g)
        return GD_RANGE;

    return gdq_neighbors(v,out,n);
}

gd_status gd_arc_id(
    const gd_index *g,uint32_t u,
    uint32_t v,uint32_t *arc)
{
    if (!g || !arc ||
        u>=GD_VERTICES || v>=GD_VERTICES)
        return GD_RANGE;

    if (u==v)
        return GD_NONEDGE;

    gd_status rc=gde_arc_id(
        g->edges,u,v,arc);

    /*
     * Preserve the original public API's
     * distinction between absent codes and
     * nonadjacent vertices.
     */
    return rc==GD_UNOCCUPIED ?
           GD_NONEDGE:rc;
}


gd_status gd_degree(
    const gd_index *g,
    uint32_t vertex,
    uint32_t *degree)
{
    if (!g)
        return GD_RANGE;

    return gdq_degree(vertex,degree);
}

gd_status gd_adjacency(
    const gd_index *g,
    uint32_t source,
    uint32_t neighbors[6],
    uint32_t arcs[6],
    uint32_t *count)
{
    if (!g)
        return GD_RANGE;

    return gde_adjacency(
        g->edges,source,neighbors,arcs,count);
}

gd_status gd_arc_endpoints(
    const gd_index *g,uint32_t arc,
    uint32_t *u,uint32_t *v)
{
    if (!g)
        return GD_RANGE;

    return gde_arc_endpoints(
        g->edges,arc,u,v);
}

gd_status gd_prefix_count(
    const gd_index *g,uint32_t depth,
    uint32_t code,uint32_t *count)
{
    if (!g)
        return GD_RANGE;

    return gdp_prefix_count(
        g->address,depth,code,count);
}

gd_status gd_prefix_page(
    const gd_index *g,uint32_t depth,
    uint32_t code,uint32_t offset,
    uint32_t limit,uint32_t *out,
    uint32_t *count)
{
    if (!g)
        return GD_RANGE;

    return gdp_prefix_page(
        g->address,depth,code,
        offset,limit,out,count);
}
