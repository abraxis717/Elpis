#include "elpis/geodome_embedded.h"
#include "elpis/geodome_packed.h"
#include "elpis/geodome.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(void)
{
    const uint8_t *image = gd_embedded_image_v1();
    const size_t size = gd_embedded_image_bytes();

    gdp_index *index = NULL;
    uint8_t *exported = NULL;

    uint64_t checksum = 0;
    uint32_t v;

    assert(image != NULL);
    assert(size == GD_EMBEDDED_BYTES);
    assert(size == GDP_IMAGE_BYTES);

    assert(gdp_import_v1(image, size, &index) == GD_OK);
    assert(index != NULL);

    for (v = 0; v < GD_VERTICES; ++v) {
        uint32_t code = UINT32_MAX;
        uint32_t resolved = UINT32_MAX;

        assert(gdp_vertex_code(index, v, &code) == GD_OK);

        assert(gdp_resolve_code(
            index, code, &resolved
        ) == GD_OK);

        assert(resolved == v);

        checksum += code;
    }

    exported = malloc(size);
    assert(exported != NULL);

    assert(gdp_export_v1(
        index, exported, size
    ) == GD_OK);

    assert(memcmp(image, exported, size) == 0);

    printf("EMBEDDED_IMAGE_BYTES=%zu\n", size);
    printf("EMBEDDED_VERTEX_ROUNDTRIPS=%u\n", GD_VERTICES);
    printf("EMBEDDED_CODE_CHECKSUM=%llu\n",
           (unsigned long long)checksum);
    printf("EMBEDDED_IMPORT_EXPORT_PARITY=PASS\n");

    assert(fwrite(exported, 1, size, stdout) == size);

    free(exported);
    gdp_destroy(index);

    return 0;
}
