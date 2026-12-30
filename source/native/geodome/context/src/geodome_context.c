/* SPDX-License-Identifier: Apache-2.0 */

#include "elpis/geodome_context.h"
#include <stdlib.h>
#include <string.h>

#define LEAF_BITS 8u
#define LEAF_SIZE (1u << LEAF_BITS)
#define LEAF_MASK (LEAF_SIZE - 1u)

typedef struct {
    uint64_t region;
    uint64_t offset;
    uint64_t generation;
} gdc_descriptor;

_Static_assert(sizeof(gdc_descriptor)==24,
               "compact directory descriptor required");

typedef struct {
    uint32_t occupied;
    uint32_t owned_count;
    unsigned char **owned;
    gdc_descriptor page[LEAF_SIZE];
} gdc_leaf;

struct gdc_directory {
    uint64_t revision;
    size_t metadata;
    size_t owned_payload;
    uint32_t page_bytes;
    uint32_t pages;
    uint32_t roots;
    uint32_t resident;
    uint32_t leaves;
    gdc_leaf **root;
};

static int valid_page_size(uint32_t n)
{
    return n == 64u || n == 128u ||
           n == 256u || n == 512u ||
           n == 1024u || n == 4096u;
}

static uint32_t page_length(const gdc_directory *d,
                            uint32_t page)
{
    uint32_t remaining =
        GDC_CAPACITY - page * d->page_bytes;

    return remaining < d->page_bytes
        ? remaining : d->page_bytes;
}


gdc_status gdc_metadata_plan(
    uint32_t page_bytes,
    size_t *out)
{
    uint32_t pages, roots;
    size_t bytes;

    if (!out || !valid_page_size(page_bytes))
        return GDC_RANGE;

    pages = (GDC_CAPACITY + page_bytes - 1u)
            / page_bytes;

    roots = (pages + LEAF_SIZE - 1u)
            / LEAF_SIZE;

    if (sizeof(gdc_leaf *) >
        (SIZE_MAX - sizeof(gdc_directory))
        / (size_t)roots)
        return GDC_LIMIT;

    bytes = sizeof(gdc_directory) +
            (size_t)roots * sizeof(gdc_leaf *);

    if (bytes > GDC_DIRECTORY_LIMIT)
        return GDC_LIMIT;

    *out = bytes;
    return GDC_OK;
}

gdc_status gdc_create(uint32_t page_bytes,
                      gdc_directory **out)
{
    gdc_directory *d;
    size_t metadata;
    gdc_status status;

    if (!out)
        return GDC_RANGE;

    status = gdc_metadata_plan(page_bytes, &metadata);
    if (status != GDC_OK)
        return status;

    d = calloc(1, sizeof(*d));
    if (!d)
        return GDC_ALLOC;

    d->page_bytes = page_bytes;
    d->pages = (GDC_CAPACITY + page_bytes - 1u)
               / page_bytes;

    d->roots = (d->pages + LEAF_SIZE - 1u)
               / LEAF_SIZE;

    d->root = calloc(d->roots, sizeof(*d->root));

    if (!d->root) {
        free(d);
        return GDC_ALLOC;
    }

    d->metadata = metadata;

    d->revision = 1u;

    *out = d;
    return GDC_OK;
}

void gdc_destroy(gdc_directory *d)
{

    uint32_t i;

    if (!d)
        return;

    for (i = 0; i < d->roots; ++i) {
        gdc_leaf *leaf = d->root[i];
        uint32_t j;
        if (!leaf)
            continue;
        if(leaf->owned){
            for(j=0;j<LEAF_SIZE;++j)
                free(leaf->owned[j]);
            free(leaf->owned);
        }
        free(leaf);
    }

    free(d->root);
    free(d);
}

gdc_status gdc_inspect(const gdc_directory *d,
                       gdc_stats *out)
{
    gdc_stats next = {0};

    if (!d || !out)
        return GDC_RANGE;

    next.revision = d->revision;
    next.metadata_bytes = d->metadata;
    next.page_bytes = d->page_bytes;
    next.logical_pages = d->pages;
    next.resident_pages = d->resident;
    next.allocated_leaves = d->leaves;

    *out = next;
    return GDC_OK;
}


#define GDC_OWNED_SIDECAR_BYTES \
    (LEAF_SIZE * sizeof(unsigned char *))

static void gdc_retire_owned(
    gdc_directory *d,gdc_leaf *leaf,uint32_t page)
{
    uint32_t lo=page & LEAF_MASK;

    if(!leaf->owned||!leaf->owned[lo])
        return;

    free(leaf->owned[lo]);
    leaf->owned[lo]=NULL;
    d->owned_payload-=page_length(d,page);

    --leaf->owned_count;

    if(!leaf->owned_count){
        free(leaf->owned);
        leaf->owned=NULL;
        d->metadata-=GDC_OWNED_SIDECAR_BYTES;
    }
}

gdc_status gdc_publish(gdc_directory *d,
                       uint32_t page,
                       uint64_t region,
                       uint64_t offset,
                       uint64_t expected_revision)
{
    uint32_t hi, lo;
    gdc_leaf *leaf;
    gdc_descriptor *entry;

    if (!d || page >= d->pages || !region)
        return GDC_RANGE;

    if (offset > UINT64_MAX -
                 (page_length(d, page) - 1u))
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    hi = page >> LEAF_BITS;
    lo = page & LEAF_MASK;
    leaf = d->root[hi];

    if (!leaf) {
        if (sizeof(*leaf) >
            GDC_DIRECTORY_LIMIT - d->metadata)
            return GDC_LIMIT;

        leaf = calloc(1, sizeof(*leaf));
        if (!leaf)
            return GDC_ALLOC;

        d->root[hi] = leaf;
        d->metadata += sizeof(*leaf);
        ++d->leaves;
    }

    entry = &leaf->page[lo];

    if (!entry->region) {
        ++leaf->occupied;
        ++d->resident;
    }

    gdc_retire_owned(d,leaf,page);
    entry->region = region;
    entry->offset = offset;
    entry->generation = d->revision + 1u;
    ++d->revision;

    return GDC_OK;
}

gdc_status gdc_remove(gdc_directory *d,
                      uint32_t page,
                      uint64_t expected_revision)
{
    uint32_t hi, lo;
    gdc_leaf *leaf;

    if (!d || page >= d->pages)
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    hi = page >> LEAF_BITS;
    lo = page & LEAF_MASK;
    leaf = d->root[hi];

    if (!leaf || !leaf->page[lo].region)
        return GDC_ABSENT;

    gdc_retire_owned(d,leaf,page);
    leaf->page[lo].region = 0;
    leaf->page[lo].offset = 0;
    leaf->page[lo].generation = 0;

    --leaf->occupied;
    --d->resident;

    if (!leaf->occupied) {
        free(leaf);
        d->root[hi] = NULL;
        d->metadata -= sizeof(*leaf);
        --d->leaves;
    }

    ++d->revision;
    return GDC_OK;
}

gdc_status gdc_resolve(const gdc_directory *d,
                       uint32_t address,
                       uint64_t expected_revision,
                       gdc_location *out)
{
    uint32_t page, within;
    const gdc_leaf *leaf;
    const gdc_descriptor *entry;
    gdc_location next = {0};

    if (!d || !out || address >= GDC_CAPACITY)
        return GDC_RANGE;

    if (expected_revision != d->revision)
        return GDC_STALE;

    page = address / d->page_bytes;
    within = address % d->page_bytes;

    leaf = d->root[page >> LEAF_BITS];

    if (!leaf)
        return GDC_ABSENT;

    entry = &leaf->page[page & LEAF_MASK];

    if (!entry->region)
        return GDC_ABSENT;

    next.region = entry->region;
    next.offset = entry->offset + within;
    next.revision = d->revision;
    next.available = page_length(d, page) - within;

    *out = next;
    return GDC_OK;
}

/*
 * Transaction preparation allocates only missing leaves.
 * Existing leaves remain untouched until all preparation
 * has succeeded.
 *
 * The serialized owner must exclude concurrent readers
 * and writers throughout this operation.
 */
gdc_status gdc_apply(
    gdc_directory *d,
    const gdc_change *changes,
    size_t count,
    uint64_t expected_revision)
{

    gdc_leaf **pending = NULL;
    size_t needed = 0;
    uint32_t last_missing = UINT32_MAX;
    uint32_t previous = 0;
    size_t i;

    if (!d || (count && !changes))
        return GDC_RANGE;

    if (count > GDC_BATCH_MAX)
        return GDC_LIMIT;

    if (expected_revision != d->revision)
        return GDC_STALE;

    if (!count)
        return GDC_OK;

    if (d->revision == UINT64_MAX)
        return GDC_EXHAUSTED;

    /*
     * Stage 1: complete validation without allocation
     * or authoritative mutation.
     */
    for (i = 0; i < count; ++i) {
        const gdc_change *c = &changes[i];
        uint32_t hi, lo;
        const gdc_leaf *leaf;

        if (c->page >= d->pages)
            return GDC_RANGE;

        if (i && c->page <= previous)
            return GDC_RANGE;

        previous = c->page;

        hi = c->page >> LEAF_BITS;
        lo = c->page & LEAF_MASK;
        leaf = d->root[hi];

        if (leaf && leaf->owned && leaf->owned[lo])
            return GDC_LIMIT;

        if (!c->region) {
            if (c->offset)
                return GDC_RANGE;

            if (!leaf || !leaf->page[lo].region)
                return GDC_ABSENT;

        } else {
            if (c->offset > UINT64_MAX -
                (page_length(d, c->page) - 1u))
                return GDC_RANGE;

            if (!leaf && hi != last_missing) {
                ++needed;
                last_missing = hi;
            }
        }
    }

    /*
     * Conservative peak directory budget:
     * do not credit leaves that may be reclaimed
     * later in the transaction.
     */
    if (needed >
        (GDC_DIRECTORY_LIMIT - d->metadata)
        / sizeof(gdc_leaf))
        return GDC_LIMIT;

    /*
     * Stage 2: prepare all missing leaves.
     * Failure leaves the authoritative directory intact.
     */
    if (needed) {
        pending = calloc(d->roots, sizeof(*pending));

        if (!pending)
            return GDC_ALLOC;

        for (i = 0; i < count; ++i) {
            uint32_t hi = changes[i].page >> LEAF_BITS;

            if (d->root[hi] || pending[hi])
                continue;

            pending[hi] = calloc(1, sizeof(gdc_leaf));

            if (!pending[hi]) {
                uint32_t j;

                for (j = 0; j < d->roots; ++j)
                    free(pending[j]);

                free(pending);
                return GDC_ALLOC;
            }
        }
    }

    /*
     * Stage 3: infallible serialized commit.
     * No allocations or external callbacks beyond
     * this point.
     */
    if (pending) {
        uint32_t j;

        for (j = 0; j < d->roots; ++j) {
            if (!pending[j])
                continue;

            d->root[j] = pending[j];
            d->metadata += sizeof(gdc_leaf);
            ++d->leaves;
        }

        free(pending);
    }

    for (i = 0; i < count; ++i) {
        const gdc_change *c = &changes[i];
        uint32_t hi = c->page >> LEAF_BITS;
        uint32_t lo = c->page & LEAF_MASK;
        gdc_leaf *leaf = d->root[hi];
        gdc_descriptor *entry = &leaf->page[lo];

        if (!c->region) {
            entry->region = 0;
            entry->offset = 0;
            entry->generation = 0;

            --leaf->occupied;
            --d->resident;

        } else {
            if (!entry->region) {
                ++leaf->occupied;
                ++d->resident;
            }

            entry->region = c->region;
            entry->offset = c->offset;
            entry->generation = d->revision + 1u;
        }

        /*
         * Reclaim only after the final operation
         * targeting this leaf.
         */
        if (!leaf->occupied &&
            (i + 1u == count ||
             (changes[i + 1u].page >> LEAF_BITS) != hi)) {

            free(leaf);
            d->root[hi] = NULL;
            d->metadata -= sizeof(gdc_leaf);
            --d->leaves;
        }
    }

    ++d->revision;

    return GDC_OK;
}

gdc_status gdc_resolve_mapping(
    const gdc_directory *d,
    uint32_t address,
    gdc_mapping *out)
{
    uint32_t page, within;
    const gdc_leaf *leaf;
    const gdc_descriptor *entry;
    gdc_mapping next = {0};

    if (!d || !out || address >= GDC_CAPACITY)
        return GDC_RANGE;

    page = address / d->page_bytes;
    within = address % d->page_bytes;

    leaf = d->root[page >> LEAF_BITS];

    if (!leaf)
        return GDC_ABSENT;

    entry = &leaf->page[page & LEAF_MASK];

    if (!entry->region)
        return GDC_ABSENT;

    next.region = entry->region;
    next.offset = entry->offset + within;
    next.generation = entry->generation;
    next.address = address;
    next.available = page_length(d, page) - within;

    *out = next;

    return GDC_OK;
}

gdc_status gdc_validate_mapping(
    const gdc_directory *d,
    const gdc_mapping *mapping)
{
    gdc_mapping current;
    gdc_status rc;

    if (!d || !mapping ||
        !mapping->generation ||
        !mapping->region)
        return GDC_RANGE;

    rc = gdc_resolve_mapping(
        d, mapping->address, &current);

    if (rc == GDC_ABSENT)
        return GDC_STALE;

    if (rc != GDC_OK)
        return rc;

    if (current.generation != mapping->generation ||
        current.region != mapping->region ||
        current.offset != mapping->offset ||
        current.available != mapping->available)
        return GDC_STALE;

    return GDC_OK;
}


/* Owner-controlled sparse physical context backing. */

gdc_status gdc_owned_prepare_cost(
    const gdc_directory *d,
    uint32_t page,
    size_t *out)
{

    const gdc_leaf *leaf;
    size_t metadata=0,payload;

    if(!d||!out||page>=d->pages)
        return GDC_RANGE;

    leaf=d->root[page>>LEAF_BITS];
    payload=page_length(d,page);

    if(!leaf)
        metadata=sizeof(gdc_leaf);

    if(!leaf||!leaf->owned){
        if(GDC_OWNED_SIDECAR_BYTES>SIZE_MAX-metadata)
            return GDC_LIMIT;
        metadata+=GDC_OWNED_SIDECAR_BYTES;
    }

    if(d->metadata>GDC_DIRECTORY_LIMIT)
        return GDC_LIMIT;

    if(metadata>GDC_DIRECTORY_LIMIT-d->metadata)
        return GDC_LIMIT;

    if(payload>SIZE_MAX-metadata)
        return GDC_LIMIT;

    *out=metadata+payload;
    return GDC_OK;

}

gdc_status gdc_owned_publish(
    gdc_directory *d,
    uint32_t page,
    const void *bytes,
    size_t length,
    uint64_t expected_revision,
    size_t peak_extra_limit)
{

    uint32_t hi,lo;
    size_t cost;
    gdc_status rc;
    gdc_leaf *leaf,*new_leaf=NULL;
    unsigned char **new_sidecar=NULL;
    unsigned char *prepared=NULL,*old=NULL;
    gdc_descriptor *entry;

    if(!d||!bytes||page>=d->pages)
        return GDC_RANGE;

    if(length!=page_length(d,page))
        return GDC_RANGE;

    if(expected_revision!=d->revision)
        return GDC_STALE;

    if(d->revision==UINT64_MAX)
        return GDC_EXHAUSTED;

    rc=gdc_owned_prepare_cost(d,page,&cost);
    if(rc!=GDC_OK)
        return rc;

    if(cost>peak_extra_limit)
        return GDC_LIMIT;

    hi=page>>LEAF_BITS;
    lo=page&LEAF_MASK;
    leaf=d->root[hi];

    if(!leaf){
        new_leaf=calloc(1,sizeof(*new_leaf));
        if(!new_leaf)
            goto allocation_failure;
        leaf=new_leaf;
    }

    if(!leaf->owned){
        new_sidecar=calloc(
            LEAF_SIZE,sizeof(*new_sidecar)
        );
        if(!new_sidecar)
            goto allocation_failure;
    }

    prepared=malloc(length);
    if(!prepared)
        goto allocation_failure;

    memcpy(prepared,bytes,length);

    /* Publication: no remaining fallible operations. */

    if(new_leaf){
        d->root[hi]=new_leaf;
        d->metadata+=sizeof(*new_leaf);
        ++d->leaves;
    }

    if(new_sidecar){
        leaf->owned=new_sidecar;
        d->metadata+=GDC_OWNED_SIDECAR_BYTES;
    }

    entry=&leaf->page[lo];
    old=leaf->owned[lo];

    if(!entry->region){
        ++leaf->occupied;
        ++d->resident;
    }

    if(!old){
        ++leaf->owned_count;
        d->owned_payload+=length;
    }

    leaf->owned[lo]=prepared;

    entry->region=(uint64_t)page+1u;
    entry->offset=0;
    entry->generation=d->revision+1u;

    ++d->revision;

    free(old);
    return GDC_OK;

allocation_failure:
    free(prepared);
    free(new_sidecar);
    free(new_leaf);
    return GDC_ALLOC;

}

gdc_status gdc_owned_copy(
    const gdc_directory *d,
    const gdc_mapping *mapping,
    void *out,
    size_t length)
{

    uint32_t page,within;
    const gdc_leaf *leaf;
    gdc_status rc;

    if(!d||!mapping||!out||!length)
        return GDC_RANGE;

    rc=gdc_validate_mapping(d,mapping);
    if(rc!=GDC_OK)
        return rc;

    if(length>mapping->available)
        return GDC_RANGE;

    page=mapping->address/d->page_bytes;
    within=mapping->address%d->page_bytes;

    leaf=d->root[page>>LEAF_BITS];

    if(!leaf||!leaf->owned||
       !leaf->owned[page&LEAF_MASK])
        return GDC_ABSENT;

    if(length>page_length(d,page)-within)
        return GDC_RANGE;

    memcpy(
        out,
        leaf->owned[page&LEAF_MASK]+within,
        length
    );

    return GDC_OK;

}

gdc_status gdc_owned_usage(
    const gdc_directory *d,
    size_t *out)
{
    if (!d || !out)
        return GDC_RANGE;

    *out = d->owned_payload;
    return GDC_OK;
}


/* M2I4: bounded, sparse owned backing transaction. */

typedef struct {
    unsigned char *payload;
} gdc_owned_batch_item;

typedef struct {
    uint32_t root;
    gdc_leaf *new_leaf;
    unsigned char **new_sidecar;
} gdc_owned_batch_root;

static int gdc_owned_add_size(size_t *value,size_t extra)
{
    if(extra>SIZE_MAX-*value)
        return 0;

    *value+=extra;
    return 1;
}

gdc_status gdc_owned_batch_plan(
    const gdc_directory *d,
    const gdc_owned_change *changes,
    size_t count,
    uint64_t expected_revision,
    gdc_owned_batch_cost *out)
{
    gdc_owned_batch_cost plan={0};
    uint32_t previous_page=0;
    uint32_t previous_publish_root=UINT32_MAX;
    size_t root_count=0;

    if(!d || !out || (count && !changes))
        return GDC_RANGE;

    if(count>GDC_BATCH_MAX)
        return GDC_LIMIT;

    if(expected_revision!=d->revision)
        return GDC_STALE;

    if(!count){
        *out=plan;
        return GDC_OK;
    }

    if(d->revision==UINT64_MAX)
        return GDC_EXHAUSTED;

    for(size_t i=0;i<count;++i){
        const gdc_owned_change *change=&changes[i];
        uint32_t hi,lo;
        const gdc_leaf *leaf;

        if(change->page>=d->pages)
            return GDC_RANGE;

        if(i && change->page<=previous_page)
            return GDC_RANGE;

        previous_page=change->page;

        hi=change->page/LEAF_SIZE;
        lo=change->page%LEAF_SIZE;

        leaf=d->root[hi];

        if(change->operation==GDC_OWNED_RETIRE){
            if(change->bytes || change->length)
                return GDC_RANGE;

            if(!leaf || !leaf->owned || !leaf->owned[lo])
                return GDC_ABSENT;

            continue;
        }

        if(change->operation!=GDC_OWNED_PUBLISH)
            return GDC_RANGE;

        if(!change->bytes ||
           change->length!=page_length(d,change->page))
            return GDC_RANGE;

        if(!gdc_owned_add_size(
            &plan.payload_prepare_bytes,change->length))
            return GDC_LIMIT;

        if(hi!=previous_publish_root){
            previous_publish_root=hi;
            ++root_count;

            if(!leaf &&
               !gdc_owned_add_size(
                   &plan.metadata_extra_bytes,sizeof(gdc_leaf)))
                return GDC_LIMIT;

            if((!leaf || !leaf->owned) &&
               !gdc_owned_add_size(
                   &plan.metadata_extra_bytes,
                   GDC_OWNED_SIDECAR_BYTES))
                return GDC_LIMIT;
        }
    }

    if(d->metadata>GDC_DIRECTORY_LIMIT ||
       plan.metadata_extra_bytes>
           GDC_DIRECTORY_LIMIT-d->metadata)
        return GDC_LIMIT;

    if(count>SIZE_MAX/sizeof(gdc_owned_batch_item) ||
       root_count>SIZE_MAX/sizeof(gdc_owned_batch_root))
        return GDC_LIMIT;

    plan.workspace_bytes=count*sizeof(gdc_owned_batch_item);

    if(!gdc_owned_add_size(
        &plan.workspace_bytes,
        root_count*sizeof(gdc_owned_batch_root)))
        return GDC_LIMIT;

    plan.peak_extra_bytes=plan.workspace_bytes;

    if(!gdc_owned_add_size(
        &plan.peak_extra_bytes,plan.metadata_extra_bytes) ||
       !gdc_owned_add_size(
        &plan.peak_extra_bytes,plan.payload_prepare_bytes))
        return GDC_LIMIT;

    *out=plan;
    return GDC_OK;
}

gdc_status gdc_owned_apply(
    gdc_directory *d,
    const gdc_owned_change *changes,
    size_t count,
    uint64_t expected_revision,
    size_t peak_extra_limit)
{
    gdc_owned_batch_cost plan;
    gdc_owned_batch_item *items=NULL;
    gdc_owned_batch_root *roots=NULL;
    size_t root_capacity,root_count=0;
    uint32_t previous_root=UINT32_MAX;
    gdc_status rc;

    rc=gdc_owned_batch_plan(
        d,changes,count,expected_revision,&plan);

    if(rc!=GDC_OK)
        return rc;

    if(!count)
        return GDC_OK;

    if(plan.peak_extra_bytes>peak_extra_limit)
        return GDC_LIMIT;

    root_capacity=
        (plan.workspace_bytes-
         count*sizeof(gdc_owned_batch_item))/
        sizeof(gdc_owned_batch_root);

    /*
     * Everything below remains private until every
     * preparation allocation has succeeded.
     */

    items=calloc(count,sizeof(*items));

    if(!items)
        return GDC_ALLOC;

    if(root_capacity){
        roots=calloc(root_capacity,sizeof(*roots));

        if(!roots)
            goto allocation_failure;
    }

    for(size_t i=0;i<count;++i){
        const gdc_owned_change *change=&changes[i];
        uint32_t hi;
        gdc_leaf *leaf;

        if(change->operation!=GDC_OWNED_PUBLISH)
            continue;

        hi=change->page/LEAF_SIZE;
        leaf=d->root[hi];

        if(hi!=previous_root){
            gdc_owned_batch_root *prepared;

            previous_root=hi;
            prepared=&roots[root_count++];
            prepared->root=hi;

            if(!leaf){
                prepared->new_leaf=calloc(1,sizeof(gdc_leaf));

                if(!prepared->new_leaf)
                    goto allocation_failure;
            }

            if(!leaf || !leaf->owned){
                prepared->new_sidecar=
                    calloc(LEAF_SIZE,sizeof(unsigned char *));

                if(!prepared->new_sidecar)
                    goto allocation_failure;
            }
        }

        items[i].payload=malloc(change->length);

        if(!items[i].payload)
            goto allocation_failure;

        memcpy(items[i].payload,change->bytes,change->length);
    }

    /*
     * Commit boundary.
     *
     * Caller serialization is mandatory.
     * No fallible allocation or external callback follows.
     */

    for(size_t i=0;i<root_count;++i){
        gdc_owned_batch_root *prepared=&roots[i];
        gdc_leaf *leaf=d->root[prepared->root];

        if(prepared->new_leaf){
            leaf=prepared->new_leaf;
            d->root[prepared->root]=leaf;
            prepared->new_leaf=NULL;

            d->metadata+=sizeof(gdc_leaf);
            ++d->leaves;
        }

        if(prepared->new_sidecar){
            leaf->owned=prepared->new_sidecar;
            prepared->new_sidecar=NULL;

            d->metadata+=GDC_OWNED_SIDECAR_BYTES;
        }
    }

    /*
     * Publish before retiring so that a mixed batch cannot
     * prematurely reclaim a leaf or sidecar needed by
     * another operation in the same transaction.
     */

    for(size_t i=0;i<count;++i){
        const gdc_owned_change *change=&changes[i];
        uint32_t hi,lo;
        gdc_leaf *leaf;
        gdc_descriptor *entry;
        unsigned char *old;

        if(change->operation!=GDC_OWNED_PUBLISH)
            continue;

        hi=change->page/LEAF_SIZE;
        lo=change->page%LEAF_SIZE;

        leaf=d->root[hi];
        entry=&leaf->page[lo];

        old=leaf->owned[lo];

        if(!entry->region){
            ++leaf->occupied;
            ++d->resident;
        }

        if(!old){
            ++leaf->owned_count;
            d->owned_payload+=change->length;
        }

        leaf->owned[lo]=items[i].payload;
        items[i].payload=NULL;

        entry->region=(uint64_t)change->page+1u;
        entry->offset=0;
        entry->generation=d->revision+1u;

        free(old);
    }

    for(size_t i=0;i<count;++i){
        const gdc_owned_change *change=&changes[i];
        uint32_t hi,lo;
        gdc_leaf *leaf;

        if(change->operation!=GDC_OWNED_RETIRE)
            continue;

        hi=change->page/LEAF_SIZE;
        lo=change->page%LEAF_SIZE;

        leaf=d->root[hi];

        gdc_retire_owned(d,leaf,change->page);

        memset(&leaf->page[lo],0,sizeof(leaf->page[lo]));

        --leaf->occupied;
        --d->resident;

        if(!leaf->occupied){
            free(leaf);
            d->root[hi]=NULL;

            d->metadata-=sizeof(gdc_leaf);
            --d->leaves;
        }
    }

    ++d->revision;

    free(roots);
    free(items);

    return GDC_OK;

allocation_failure:

    for(size_t i=0;i<count;++i)
        free(items[i].payload);

    for(size_t i=0;i<root_count;++i){
        free(roots[i].new_sidecar);
        free(roots[i].new_leaf);
    }

    free(roots);
    free(items);

    return GDC_ALLOC;
}
