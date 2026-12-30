/* SPDX-License-Identifier: Apache-2.0 */
#include <elpis/geodome.h>
#include <elpis/geodome_sparse.h>
#include <elpis/geodome_packed.h>
#include <elpis/geodome_embedded.h>

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    const uint8_t *image=gd_embedded_image_v1();
    size_t bytes=gd_embedded_image_bytes();

    gd_index *a=NULL;
    gd_index *b=NULL;
    gd_index *owned=NULL;

    gdp_index *borrowed=NULL;
    gdp_index *copied=NULL;

    size_t planned=0;

    assert(gd_create(&a)==GD_OK);
    assert(gd_create(&b)==GD_OK);

    assert(a!=b);

    assert(ct_index_payload_plan(&planned));
    assert(gd_payload_bytes(a)==planned);
    assert(gd_payload_bytes(b)==planned);
    assert(planned<=1048576u);

    assert(gdp_borrow_v1(
        image,bytes,&borrowed)==GD_OK);

    uint8_t *temporary=malloc(bytes);
    assert(temporary);

    memcpy(temporary,image,bytes);

    assert(gdp_import_v1(
        temporary,bytes,&copied)==GD_OK);

    assert(gdsparse_create(
        temporary,bytes,&owned)==GD_OK);

    /* Owned imports must survive destruction
       of the caller's original image. */
    memset(temporary,0,bytes);
    free(temporary);

    uint64_t checksum=0;

    for (uint32_t v=0;v<GD_VERTICES;++v) {
        uint32_t ca,cb,cc,cd,ce,back;

        assert(gd_vertex_code(a,v,&ca)==GD_OK);
        assert(gd_vertex_code(b,v,&cb)==GD_OK);
        assert(gd_vertex_code(owned,v,&cc)==GD_OK);

        assert(gdp_vertex_code(
            borrowed,v,&cd)==GD_OK);

        assert(gdp_vertex_code(
            copied,v,&ce)==GD_OK);

        assert(ca==cb && cb==cc);
        assert(cc==cd && cd==ce);

        assert(gd_resolve_code(a,ca,&back)==GD_OK);
        assert(back==v);

        checksum+=ca;
    }

    assert(checksum==UINT64_C(59292785137));

    gd_destroy(a);
    gd_destroy(owned);
    gdp_destroy(copied);
    gdp_destroy(borrowed);

    /* Destroying one owner must not invalidate
       another owner of the immutable image. */
    for (uint32_t v=0;v<GD_VERTICES;++v) {
        uint32_t code,back;

        assert(gd_vertex_code(b,v,&code)==GD_OK);
        assert(gd_resolve_code(b,code,&back)==GD_OK);
        assert(back==v);
    }

    gd_destroy(b);

    assert(gd_create(NULL)==GD_RANGE);

    gdp_index *sentinel=NULL;

    assert(gdp_borrow_v1(
        image,bytes-1,&sentinel)==GD_RANGE);

    assert(sentinel==NULL);

    uint8_t *corrupt=malloc(bytes);
    assert(corrupt);

    memcpy(corrupt,image,bytes);
    corrupt[bytes/2]^=1u;

    assert(gdp_borrow_v1(
        corrupt,bytes,&sentinel)==GD_INVARIANT);

    assert(sentinel==NULL);

    free(corrupt);

    printf("PACKED_HANDLE_BYTES=%zu\n",
           gdp_handle_bytes());

    printf("TOPOLOGY_PAYLOAD_BYTES=%zu\n",planned);

    printf("CANONICAL_VERTEX_PARITY=%u/%u\n",
           GD_VERTICES,GD_VERTICES);

    printf("CANONICAL_CODE_CHECKSUM=%llu\n",
           (unsigned long long)checksum);

    puts("OWNED_IMAGE_LIFETIME_INDEPENDENCE=PASS");
    puts("BORROWED_OWNER_LIFETIME_INDEPENDENCE=PASS");
    puts("CORRUPTED_BORROWED_IMAGE_REFUSAL=PASS");
    puts("PAYLOAD_PLANNER_PARITY=PASS");
    puts("ONE_MIB_TOPOLOGY_BUDGET=PASS");
    puts("OWNERSHIP_QUALIFICATION=PASS");

    return 0;
}
