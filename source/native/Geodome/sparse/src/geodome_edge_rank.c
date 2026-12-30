/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_edge_rank.h>
#include <stdlib.h>

struct gde_index {
    uint32_t checkpoint[GDE_CHECKPOINTS];
    uint8_t count[GDE_COUNT_BYTES];
};

/*
 * Each vertex contributes zero through six
 * forward edges to the canonical edge sequence.
 */
static uint32_t count_get(
    const gde_index *g,
    uint32_t vertex)
{
    uint32_t bit=vertex*3u;
    uint32_t byte=bit>>3;
    unsigned shift=bit&7u;

    uint32_t x=g->count[byte];

    if (shift>5u)
        x|=(uint32_t)g->count[byte+1u]<<8;

    return (x>>shift)&7u;
}

/*
 * Constructor-only insertion into zeroed storage.
 */
static void count_set(
    gde_index *g,
    uint32_t vertex,
    uint32_t count)
{
    uint32_t bit=vertex*3u;
    uint32_t byte=bit>>3;
    unsigned shift=bit&7u;

    uint32_t x=count<<shift;

    g->count[byte]|=(uint8_t)x;

    if (shift>5u)
        g->count[byte+1u]|=(uint8_t)(x>>8);
}

/*
 * Number of canonical edges preceding vertex.
 *
 * At most 31 packed-count reads.
 */
static uint32_t prefix(
    const gde_index *g,
    uint32_t vertex)
{
    uint32_t block=vertex/GDE_BLOCK;
    uint32_t total=g->checkpoint[block];

    for (uint32_t v=block*GDE_BLOCK;
         v<vertex;++v)
        total+=count_get(g,v);

    return total;
}

gd_status gde_create(gde_index **out)
{
    if (!out)
        return GD_RANGE;

    gde_index *g=calloc(1,sizeof(*g));

    if (!g)
        return GD_ALLOC;

    uint32_t total=0;

    for (uint32_t v=0;v<GD_VERTICES;++v) {
        if (v%GDE_BLOCK==0)
            g->checkpoint[v/GDE_BLOCK]=total;

        uint32_t neighbors[6],n;

        if (gdq_neighbors(v,neighbors,&n)!=GD_OK) {
            free(g);
            return GD_INVARIANT;
        }

        uint32_t count=0;

        for (uint32_t i=0;i<n;++i)
            count+=(neighbors[i]>v);

        if (count>6u) {
            free(g);
            return GD_INVARIANT;
        }

        count_set(g,v,count);
        total+=count;
    }

    g->checkpoint[GDE_BLOCKS]=total;

    if (total!=GD_EDGES) {
        free(g);
        return GD_INVARIANT;
    }

    *out=g;

    return GD_OK;
}

void gde_destroy(gde_index *g)
{
    free(g);
}

size_t gde_payload_bytes(const gde_index *g)
{
    return g ? sizeof(*g) : 0u;
}

gd_status gde_edge_id(
    const gde_index *g,
    uint32_t u,
    uint32_t v,
    uint32_t *edge)
{
    if (!g || !edge ||
        u>=GD_VERTICES ||
        v>=GD_VERTICES ||
        u==v)
        return GD_RANGE;

    uint32_t lo=u<v ? u:v;
    uint32_t hi=u<v ? v:u;

    uint32_t neighbors[6],n;

    if (gdq_neighbors(lo,neighbors,&n)!=GD_OK)
        return GD_INVARIANT;

    uint32_t rank=prefix(g,lo);

    for (uint32_t i=0;i<n;++i) {
        if (neighbors[i]<=lo)
            continue;

        if (neighbors[i]==hi) {
            if (rank>=GD_EDGES)
                return GD_INVARIANT;

            *edge=rank;

            return GD_OK;
        }

        ++rank;
    }

    return GD_UNOCCUPIED;
}

gd_status gde_edge_endpoints(
    const gde_index *g,
    uint32_t edge,
    uint32_t *lo,
    uint32_t *hi)
{
    if (!g || !lo || !hi || lo==hi ||
        edge>=GD_EDGES)
        return GD_RANGE;

    /*
     * Find the last checkpoint not exceeding
     * the requested edge.
     *
     * Handles repeated checkpoints caused by
     * blocks with zero forward edges.
     */
    uint32_t left=0;
    uint32_t right=GDE_BLOCKS;

    while (left+1u<right) {
        uint32_t mid=left+(right-left)/2u;

        if (g->checkpoint[mid]<=edge)
            left=mid;
        else
            right=mid;
    }

    uint32_t rank=g->checkpoint[left];
    uint32_t begin=left*GDE_BLOCK;
    uint32_t end=begin+GDE_BLOCK;

    if (end>GD_VERTICES)
        end=GD_VERTICES;

    for (uint32_t v=begin;v<end;++v) {
        uint32_t count=count_get(g,v);

        if (edge-rank<count) {
            uint32_t neighbors[6],n;

            if (gdq_neighbors(v,neighbors,&n)!=GD_OK)
                return GD_INVARIANT;

            uint32_t offset=edge-rank;

            for (uint32_t i=0;i<n;++i) {
                if (neighbors[i]<=v)
                    continue;

                if (!offset) {
                    *lo=v;
                    *hi=neighbors[i];

                    return GD_OK;
                }

                --offset;
            }

            return GD_INVARIANT;
        }

        rank+=count;
    }

    return GD_INVARIANT;
}

gd_status gde_arc_id(
    const gde_index *g,
    uint32_t source,
    uint32_t destination,
    uint32_t *arc)
{
    if (!arc)
        return GD_RANGE;

    uint32_t edge;

    gd_status rc=gde_edge_id(
        g,source,destination,&edge);

    if (rc!=GD_OK)
        return rc;

    *arc=2u*edge+(source>destination);

    return GD_OK;
}


gd_status gde_adjacency(
    const gde_index *g,
    uint32_t source,
    uint32_t neighbors[6],
    uint32_t arcs[6],
    uint32_t *count)
{
    if (!g || !neighbors || !arcs || !count ||
        neighbors==arcs || source>=GD_VERTICES)
        return GD_RANGE;

    uint32_t vertices[6],next[6],degree;

    if (gdq_neighbors(source,vertices,&degree)!=GD_OK ||
        degree<5u || degree>6u)
        return GD_INVARIANT;

    uint32_t forward_rank=prefix(g,source);
    uint32_t forward_count=0;

    for (uint32_t i=0;i<degree;++i) {
        uint32_t v=vertices[i];

        if (v>=GD_VERTICES || v==source)
            return GD_INVARIANT;

        if (v>source) {
            if (forward_rank>=GD_EDGES)
                return GD_INVARIANT;

            next[i]=2u*forward_rank++;
            ++forward_count;
        } else {
            gd_status rc=gde_arc_id(
                g,source,v,&next[i]);

            if (rc!=GD_OK)
                return rc;
        }
    }

    if (forward_count!=count_get(g,source))
        return GD_INVARIANT;

    for (uint32_t i=0;i<degree;++i) {
        neighbors[i]=vertices[i];
        arcs[i]=next[i];
    }

    *count=degree;

    return GD_OK;
}

gd_status gde_arc_endpoints(
    const gde_index *g,
    uint32_t arc,
    uint32_t *source,
    uint32_t *destination)
{
    if (!source || !destination ||
        source==destination || arc>=GD_ARCS)
        return GD_RANGE;

    uint32_t lo,hi;

    gd_status rc=gde_edge_endpoints(
        g,arc/2u,&lo,&hi);

    if (rc!=GD_OK)
        return rc;

    if (arc&1u) {
        *source=hi;
        *destination=lo;
    } else {
        *source=lo;
        *destination=hi;
    }

    return GD_OK;
}
