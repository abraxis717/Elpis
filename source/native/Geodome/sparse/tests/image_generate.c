/* SPDX-License-Identifier: Apache-2.0 */

#include <elpis/geodome_packed.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(x) do { \
    if (!(x)) { \
        fprintf(stderr, "FAIL line=%d: %s\n", \
                __LINE__, #x); \
        exit(1); \
    } \
} while (0)

int main(int argc, char **argv)
{
    CHECK(argc == 2);

    gd_index *reference = NULL;
    gdp_index *packed = NULL;

    CHECK(gd_create(&reference) == GD_OK);
    CHECK(gdp_create(reference, &packed) == GD_OK);

    gd_destroy(reference);

    uint8_t *image = malloc(GDP_IMAGE_BYTES);

    CHECK(image != NULL);

    CHECK(gdp_export_v1(
        packed, image, GDP_IMAGE_BYTES) == GD_OK);

    FILE *f = fopen(argv[1], "wb");

    CHECK(f != NULL);

    CHECK(fwrite(image, 1, GDP_IMAGE_BYTES, f)
          == GDP_IMAGE_BYTES);

    CHECK(fclose(f) == 0);

    printf("GENERATED_IMAGE_BYTES=%u\n",
           GDP_IMAGE_BYTES);

    free(image);
    gdp_destroy(packed);

    puts("CANONICAL_IMAGE_GENERATION=PASS");

    return 0;
}
