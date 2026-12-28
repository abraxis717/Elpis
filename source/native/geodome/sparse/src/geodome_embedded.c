#include "elpis/geodome_embedded.h"

static const uint8_t canonical_image[] = {
#include "geodome_embedded_v1.inc"
};

_Static_assert(
    sizeof(canonical_image) == GD_EMBEDDED_BYTES,
    "Canonical image size mismatch"
);

const uint8_t *gd_embedded_image_v1(void)
{
    return canonical_image;
}

size_t gd_embedded_image_bytes(void)
{
    return sizeof(canonical_image);
}
