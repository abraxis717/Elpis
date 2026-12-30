/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_packed.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <elpis/sha256.h>

#define GDP_MASK UINT32_C(0x3ffff)

struct gdp_index {
    const uint8_t *vertex_rank;
    const uint8_t *rank_vertex;
};

static gdp_index *gdp_allocate_owned(void)
{
    gdp_index *g=calloc(1,sizeof(*g)+GDP_IMAGE_BYTES);

    if (g) {
        uint8_t *storage=(uint8_t *)(g+1);
        g->vertex_rank=storage;
        g->rank_vertex=storage+GDP_ARRAY_BYTES;
    }

    return g;
}

size_t gdp_handle_bytes(void)
{
    return sizeof(gdp_index);
}

/*
 * Explicit byte packing:
 * no unaligned typed loads, native-endian dependency,
 * or reads beyond the allocated array.
 *
 * 18-bit entries begin at bit offsets 0, 2, 4 or 6.
 * Each entry therefore occupies at most three bytes.
 */
static uint32_t packed_get(
    const uint8_t *a, uint32_t index)
{
    uint32_t bit = index * GDP_BITS;
    uint32_t byte = bit >> 3;
    uint32_t shift = bit & 7u;

    uint32_t word =
        (uint32_t)a[byte] |
        ((uint32_t)a[byte + 1u] << 8) |
        ((uint32_t)a[byte + 2u] << 16);

    return (word >> shift) & GDP_MASK;
}

#ifndef GDP_STANDALONE
static void packed_set(
    uint8_t *a, uint32_t index, uint32_t value)
{
    uint32_t bit = index * GDP_BITS;
    uint32_t byte = bit >> 3;
    uint32_t shift = bit & 7u;

    uint32_t word =
        (uint32_t)a[byte] |
        ((uint32_t)a[byte + 1u] << 8) |
        ((uint32_t)a[byte + 2u] << 16);

    word &= ~(GDP_MASK << shift);
    word |= (value & GDP_MASK) << shift;

    a[byte] = (uint8_t)word;
    a[byte + 1u] = (uint8_t)(word >> 8);
    a[byte + 2u] = (uint8_t)(word >> 16);
}

#endif

static uint32_t pow7(uint32_t depth)
{
    uint32_t n = 1;

    while (depth--)
        n *= 7u;

    return n;
}

/*
 * Balanced seven-way subdivision of the canonical
 * BFS rank interval.
 */
static uint32_t rank_code(uint32_t rank)
{
    uint32_t n = GD_VERTICES;
    uint32_t code = 0;

    for (uint32_t level = 0; level < GD_DEPTH; ++level) {
        uint32_t q = n / 7u;
        uint32_t r = n % 7u;
        uint32_t large = r * (q + 1u);
        uint32_t digit;

        if (rank < large) {
            digit = rank / (q + 1u);
            rank %= q + 1u;
            n = q + 1u;
        } else {
            rank -= large;
            digit = r + rank / q;
            rank %= q;
            n = q;
        }

        code = code * 7u + digit;
    }

    return code;
}

/*
 * Arithmetic inverse of the rank subdivision.
 * Empty prefixes are represented by zero length.
 */
static gd_status prefix_span(
    uint32_t depth,
    uint32_t code,
    uint32_t *start,
    uint32_t *length)
{
    if (depth > GD_DEPTH || code >= pow7(depth))
        return GD_RANGE;

    uint32_t lo = 0;
    uint32_t n = GD_VERTICES;
    uint32_t divisor = pow7(depth);

    for (uint32_t level = 0; level < depth; ++level) {
        divisor /= 7u;

        uint32_t digit = code / divisor;
        code %= divisor;

        uint32_t q = n / 7u;
        uint32_t r = n % 7u;

        lo += digit * q + (digit < r ? digit : r);
        n = q + (digit < r ? 1u : 0u);
    }

    *start = lo;
    *length = n;

    return GD_OK;
}

#ifndef GDP_STANDALONE
gd_status gdp_create(
    const gd_index *reference,
    gdp_index **out)
{
    if (!reference || !out)
        return GD_RANGE;

    gdp_index *g = gdp_allocate_owned();

    if (!g)
        return GD_ALLOC;

    /*
     * Import every canonical vertex using the
     * arithmetic rank inverse.
     */
    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t code, rank, length;

        if (gd_vertex_code(reference, v, &code) != GD_OK ||
            prefix_span(GD_DEPTH, code,
                        &rank, &length) != GD_OK ||
            length != 1u ||
            rank >= GD_VERTICES ||
            rank_code(rank) != code) {

            free(g);
            return GD_INVARIANT;
        }

        packed_set((uint8_t *)g->vertex_rank, v, rank);
        packed_set((uint8_t *)g->rank_vertex, rank, v);
    }

    /*
     * Complete permutation bijection check.
     */
    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t rank = packed_get(g->vertex_rank, v);

        if (rank >= GD_VERTICES ||
            packed_get(g->rank_vertex, rank) != v) {

            free(g);
            return GD_INVARIANT;
        }
    }

    *out = g;

    return GD_OK;
}

#endif

void gdp_destroy(gdp_index *g)
{
    free(g);
}

size_t gdp_payload_bytes(const gdp_index *g)
{
    return g ? sizeof(*g)+GDP_IMAGE_BYTES : 0;
}

gd_status gdp_vertex_code(
    const gdp_index *g,
    uint32_t vertex,
    uint32_t *code)
{
    if (!g || !code || vertex >= GD_VERTICES)
        return GD_RANGE;

    *code = rank_code(
        packed_get(g->vertex_rank, vertex));

    return GD_OK;
}

gd_status gdp_resolve_code(
    const gdp_index *g,
    uint32_t code,
    uint32_t *vertex)
{
    uint32_t rank, length;

    if (!g || !vertex)
        return GD_RANGE;

    gd_status rc = prefix_span(
        GD_DEPTH, code, &rank, &length);

    if (rc != GD_OK)
        return rc;

    if (!length)
        return GD_UNOCCUPIED;

    *vertex = packed_get(g->rank_vertex, rank);

    return GD_OK;
}

gd_status gdp_prefix_count(
    const gdp_index *g,
    uint32_t depth,
    uint32_t code,
    uint32_t *count)
{
    uint32_t start, length;

    if (!g || !count)
        return GD_RANGE;

    gd_status rc = prefix_span(
        depth, code, &start, &length);

    if (rc != GD_OK)
        return rc;

    *count = length;

    return GD_OK;
}

gd_status gdp_prefix_page(
    const gdp_index *g,
    uint32_t depth,
    uint32_t code,
    uint32_t offset,
    uint32_t limit,
    uint32_t *out,
    uint32_t *count)
{
    uint32_t start, length;

    if (!g || !out || !count ||
        !limit || limit > GD_PAGE_MAX)
        return GD_RANGE;

    gd_status rc = prefix_span(
        depth, code, &start, &length);

    if (rc != GD_OK || offset > length)
        return GD_RANGE;

    uint32_t n = length - offset;

    if (n > limit)
        n = limit;

    for (uint32_t i = 0; i < n; ++i)
        out[i] = packed_get(
            g->rank_vertex, start + offset + i);

    *count = n;

    return GD_OK;
}

/*
 * Canonical image serialization.
 *
 * The image contains two packed 18-bit permutations.
 * The final unused bits must be zero.
 */
gd_status gdp_export_v1(
    const gdp_index *g,
    uint8_t *out,
    size_t bytes)
{
    if (!g || !out || bytes != GDP_IMAGE_BYTES)
        return GD_RANGE;

    memcpy(out, g->vertex_rank, GDP_ARRAY_BYTES);

    memcpy(out + GDP_ARRAY_BYTES,
           g->rank_vertex, GDP_ARRAY_BYTES);

    return GD_OK;
}

static int gdp_image_identity(const gdp_index *g)
{
    elpis_sha256_ctx ctx;
    uint8_t digest[32];
    char hex[65];

    const unsigned used =
        (GD_VERTICES * GDP_BITS) & 7u;

    if (used) {
        uint8_t mask = (uint8_t)(0xffu << used);

        if ((g->vertex_rank[GDP_ARRAY_BYTES-1u] & mask) ||
            (g->rank_vertex[GDP_ARRAY_BYTES-1u] & mask))
            return 0;
    }

    elpis_sha256_init(&ctx);

    for (uint32_t v = 0; v < GD_VERTICES; ++v) {
        uint32_t rank =
            packed_get(g->vertex_rank, v);

        if (rank >= GD_VERTICES)
            return 0;

        if (packed_get(g->rank_vertex, rank) != v)
            return 0;

        uint32_t code = rank_code(rank);
        uint8_t pair[8];

        for (unsigned i = 0; i < 4; ++i) {
            pair[i] = (uint8_t)(v >> (8u*i));

            pair[4u+i] =
                (uint8_t)(code >> (8u*i));
        }

        elpis_sha256_update(&ctx, pair, sizeof(pair));
    }

    elpis_sha256_final(&ctx, digest);
    elpis_hex32(digest, hex);

    return strcmp(hex,
        "abe96202b554608bd8f5e702b70459daa"
        "af4ab33eb7dfd058723fd4d1724f51b") == 0;
}

gd_status gdp_import_v1(
    const uint8_t *image,
    size_t bytes,
    gdp_index **out)
{
    if (!image || !out || bytes != GDP_IMAGE_BYTES)
        return GD_RANGE;

    gdp_index *g = gdp_allocate_owned();

    if (!g)
        return GD_ALLOC;

    memcpy((uint8_t *)g->vertex_rank,
           image, GDP_ARRAY_BYTES);

    memcpy((uint8_t *)g->rank_vertex,
           image + GDP_ARRAY_BYTES,
           GDP_ARRAY_BYTES);

    if (!gdp_image_identity(g)) {
        free(g);
        return GD_INVARIANT;
    }

    *out = g;

    return GD_OK;
}


/*
 * Caller guarantees immutable image storage
 * for the complete lifetime of the returned index.
 *
 * Destruction releases only the index handle.
 */
gd_status gdp_borrow_v1(
    const uint8_t *image,
    size_t bytes,
    gdp_index **out)
{
    if (!image || !out || bytes!=GDP_IMAGE_BYTES)
        return GD_RANGE;

    gdp_index *g=malloc(sizeof(*g));

    if (!g)
        return GD_ALLOC;

    g->vertex_rank=image;
    g->rank_vertex=image+GDP_ARRAY_BYTES;

    if (!gdp_image_identity(g)) {
        free(g);
        return GD_INVARIANT;
    }

    *out=g;
    return GD_OK;
}
