/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_procedural.h>
#include <math.h>
#include <string.h>

#define FREQ 120u
#define EDGE_INTERIOR 119u
#define FACE_INTERIOR 7021u
#define INTERIOR_START 3582u
#define FACES_PER_BASE 14400u

static const uint8_t base_faces[20][3] = {
    {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},
    {1,5,9},{5,11,4},{11,10,2},{10,7,6},{7,1,8},
    {3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},
    {4,9,5},{2,4,11},{6,2,10},{8,6,7},{9,8,1}
};

/*
 * Generated from the canonical base-face table.
 * Entries retain lexicographic base-edge numbering.
 */
static const uint8_t base_edges[30][2] = {
    {0,1},
    {0,5},
    {0,7},
    {0,10},
    {0,11},
    {1,5},
    {1,7},
    {1,8},
    {1,9},
    {2,3},
    {2,4},
    {2,6},
    {2,10},
    {2,11},
    {3,4},
    {3,6},
    {3,8},
    {3,9},
    {4,5},
    {4,9},
    {4,11},
    {5,9},
    {5,11},
    {6,7},
    {6,8},
    {6,10},
    {7,8},
    {7,10},
    {8,9},
    {10,11},
};

static const uint8_t base_edge_ids[12][12] = {
    {255,0,255,255,255,1,255,2,255,255,3,4},
    {255,255,255,255,255,5,255,6,7,8,255,255},
    {255,255,255,9,10,255,11,255,255,255,12,13},
    {255,255,255,255,14,255,15,255,16,17,255,255},
    {255,255,255,255,255,18,255,255,255,19,255,20},
    {255,255,255,255,255,255,255,255,255,21,255,22},
    {255,255,255,255,255,255,255,23,24,255,25,255},
    {255,255,255,255,255,255,255,255,26,255,27,255},
    {255,255,255,255,255,255,255,255,255,28,255,255},
    {255,255,255,255,255,255,255,255,255,255,255,255},
    {255,255,255,255,255,255,255,255,255,255,255,29},
    {255,255,255,255,255,255,255,255,255,255,255,255},
};

static const uint8_t first_vertex_face[12] = {
    0,1,7,10,6,0,8,2,9,5,3,0
};

static const uint8_t first_edge_face[30] = {
    1,0,2,3,0,1,2,9,5,11,11,12,7,7,10,12,13,10,6,10,6,5,0,8,13,8,9,3,14,4
};


/*
 * Start of an interior-vertex row.
 * i is the original positive barycentric weight.
 */
static uint32_t interior_row(uint32_t i)
{
    return (i-1u)*(FREQ-1u) -
           (i-1u)*i/2u;
}

/*
 * Start of a triangular face row.
 * Each row contains 2*(FREQ-i)-1 faces.
 */
static uint32_t face_row(uint32_t i)
{
    return i*(2u*FREQ-i);
}

static uint32_t vertex_id(
    uint32_t fid,
    uint32_t i,
    uint32_t j,
    uint32_t k)
{
    uint32_t w[3] = {i,j,k};
    uint32_t v[3], weights[3], n = 0;

    for (unsigned t = 0; t < 3; ++t) {
        if (w[t]) {
            v[n] = base_faces[fid][t];
            weights[n++] = w[t];
        }
    }

    if (n == 1)
        return v[0];

    if (n == 2) {
        uint32_t lo = v[0];
        uint32_t hi = v[1];
        uint32_t wh = weights[1];

        if (lo > hi) {
            lo = v[1];
            hi = v[0];
            wh = weights[0];
        }

        return 12u +
               base_edge_ids[lo][hi]*EDGE_INTERIOR +
               wh - 1u;
    }

    return INTERIOR_START +
           fid*FACE_INTERIOR +
           interior_row(i) + j - 1u;
}

/*
 * Recover the canonical first-encounter face and
 * barycentric weights for a vertex.
 */
static void vertex_weights(
    uint32_t vertex,
    uint32_t *fid,
    uint32_t w[3])
{
    w[0] = w[1] = w[2] = 0;

    if (vertex < 12u) {
        *fid = first_vertex_face[vertex];

        for (unsigned t = 0; t < 3; ++t)
            if (base_faces[*fid][t] == vertex)
                w[t] = FREQ;

        return;
    }

    if (vertex < INTERIOR_START) {
        uint32_t x = vertex - 12u;
        uint32_t edge = x / EDGE_INTERIOR;
        uint32_t wh = x % EDGE_INTERIOR + 1u;

        uint32_t lo = base_edges[edge][0];
        uint32_t hi = base_edges[edge][1];

        *fid = first_edge_face[edge];

        for (unsigned t = 0; t < 3; ++t) {
            uint32_t v = base_faces[*fid][t];

            if (v == lo)
                w[t] = FREQ - wh;
            else if (v == hi)
                w[t] = wh;
        }

        return;
    }

    uint32_t x = vertex - INTERIOR_START;

    *fid = x / FACE_INTERIOR;
    x %= FACE_INTERIOR;

    uint32_t lo = 1u;
    uint32_t hi = FREQ-1u;

    while (lo + 1u < hi) {
        uint32_t mid = lo + (hi-lo)/2u;

        if (interior_row(mid) <= x)
            lo = mid;
        else
            hi = mid;
    }

    w[0] = lo;
    w[1] = x - interior_row(lo) + 1u;
    w[2] = FREQ - w[0] - w[1];
}

gd_status gdq_xyz(uint32_t vertex, double out[3])
{
    if (!out || vertex >= GD_VERTICES)
        return GD_RANGE;

    uint32_t fid, w[3];

    vertex_weights(vertex, &fid, w);

    /*
     * Reproduce the original floating-point
     * expression order exactly.
     */
    double p = (1+sqrt(5.0))/2;

    double base[12][3] = {
        {-1,p,0},{1,p,0},{-1,-p,0},{1,-p,0},
        {0,-1,p},{0,1,p},{0,-1,-p},{0,1,-p},
        {p,0,-1},{p,0,1},{-p,0,-1},{-p,0,1}
    };

    for (unsigned a = 0; a < 12; ++a) {
        double *v = base[a];

        double norm = sqrt(
            v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);

        for (unsigned t = 0; t < 3; ++t)
            v[t] /= norm;
    }

    const uint8_t *f = base_faces[fid];

    double xyz[3];

    for (unsigned t = 0; t < 3; ++t)
        xyz[t] = (
            w[0]*base[f[0]][t] +
            w[1]*base[f[1]][t] +
            w[2]*base[f[2]][t]
        ) / FREQ;

    double norm = sqrt(
        xyz[0]*xyz[0]+xyz[1]*xyz[1]+xyz[2]*xyz[2]);

    if (!(norm > 0) || !isfinite(norm))
        return GD_INVARIANT;

    for (unsigned t = 0; t < 3; ++t)
        xyz[t] /= norm;

    memcpy(out, xyz, sizeof(xyz));

    return GD_OK;
}

gd_status gdq_face(uint32_t face, uint32_t out[3])
{
    if (!out || face >= GD_FACES)
        return GD_RANGE;

    uint32_t fid = face / FACES_PER_BASE;
    uint32_t local = face % FACES_PER_BASE;

    uint32_t lo = 0;
    uint32_t hi = FREQ;

    while (lo + 1u < hi) {
        uint32_t mid = lo + (hi-lo)/2u;

        if (face_row(mid) <= local)
            lo = mid;
        else
            hi = mid;
    }

    uint32_t i = lo;
    uint32_t offset = local - face_row(i);
    uint32_t j = offset / 2u;
    uint32_t k = FREQ-i-j;

    uint32_t b = vertex_id(fid,i+1u,j,k-1u);
    uint32_t c = vertex_id(fid,i,j+1u,k-1u);

    uint32_t result[3];

    if (!(offset & 1u)) {
        result[0] = vertex_id(fid,i,j,k);
        result[1] = b;
        result[2] = c;
    } else {
        result[0] = b;
        result[1] = vertex_id(
            fid,i+1u,j+1u,k-2u);
        result[2] = c;
    }

    memcpy(out, result, sizeof(result));

    return GD_OK;
}

size_t gdq_static_bytes(void)
{
    return sizeof(base_faces) +
           sizeof(base_edges) +
           sizeof(base_edge_ids) +
           sizeof(first_vertex_face) +
           sizeof(first_edge_face);
}

gd_status gdq_degree(
    uint32_t vertex,
    uint32_t *degree)
{
    if (!degree || vertex >= GD_VERTICES)
        return GD_RANGE;

    *degree = vertex < 12u ? 5u : 6u;

    return GD_OK;
}

/*
 * Insert a unique neighbor in ascending order.
 * The bounded result array never exceeds six entries.
 */
static int insert_neighbor(
    uint32_t result[6],
    uint32_t *count,
    uint32_t vertex)
{
    uint32_t pos = 0;

    while (pos < *count && result[pos] < vertex)
        ++pos;

    if (pos < *count && result[pos] == vertex)
        return 1;

    if (*count >= 6u)
        return 0;

    for (uint32_t i = *count; i > pos; --i)
        result[i] = result[i-1u];

    result[pos] = vertex;
    ++*count;

    return 1;
}

/*
 * Generate local neighbors by transferring one unit
 * of barycentric weight between two coordinates.
 */
static int local_neighbors(
    uint32_t fid,
    const uint32_t w[3],
    uint32_t result[6],
    uint32_t *count)
{
    for (unsigned from = 0; from < 3; ++from) {
        if (!w[from])
            continue;

        for (unsigned to = 0; to < 3; ++to) {
            if (from == to)
                continue;

            uint32_t q[3] = {w[0],w[1],w[2]};

            --q[from];
            ++q[to];

            uint32_t v = vertex_id(
                fid,q[0],q[1],q[2]);

            if (v >= GD_VERTICES ||
                !insert_neighbor(result,count,v))
                return 0;
        }
    }

    return 1;
}

gd_status gdq_neighbors(
    uint32_t vertex,
    uint32_t out[6],
    uint32_t *count)
{
    if (!out || !count || vertex >= GD_VERTICES)
        return GD_RANGE;

    uint32_t result[6] = {0};
    uint32_t n = 0;

    if (vertex >= INTERIOR_START) {
        /*
         * Interior vertices belong to exactly one
         * base face.
         */
        uint32_t fid, w[3];

        vertex_weights(vertex,&fid,w);

        if (!local_neighbors(fid,w,result,&n))
            return GD_INVARIANT;

    } else {
        /*
         * Boundary vertices:
         * enumerate only the twenty immutable base
         * faces, not the subdivided face population.
         */
        uint32_t lo, hi, wh;

        if (vertex < 12u) {
            lo = vertex;
            hi = vertex;
            wh = 0;
        } else {
            uint32_t x = vertex-12u;
            uint32_t edge = x/EDGE_INTERIOR;

            lo = base_edges[edge][0];
            hi = base_edges[edge][1];
            wh = x%EDGE_INTERIOR+1u;
        }

        for (uint32_t fid=0; fid<20u; ++fid) {
            uint32_t w[3] = {0};
            uint32_t sum = 0;

            for (unsigned t=0; t<3; ++t) {
                uint32_t v = base_faces[fid][t];

                if (v == lo)
                    w[t] = FREQ-wh;
                else if (v == hi)
                    w[t] = wh;

                sum += w[t];
            }

            if (sum != FREQ)
                continue;

            if (!local_neighbors(fid,w,result,&n))
                return GD_INVARIANT;
        }
    }

    uint32_t expected = vertex < 12u ? 5u : 6u;

    if (n != expected)
        return GD_INVARIANT;

    for (uint32_t i=0; i<n; ++i)
        if (result[i] == vertex)
            return GD_INVARIANT;

    memcpy(out,result,n*sizeof(*out));
    *count = n;

    return GD_OK;
}
