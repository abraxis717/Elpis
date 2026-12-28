#ifndef ELPIS_GEODOME_EMBEDDED_H
#define ELPIS_GEODOME_EMBEDDED_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GD_EMBEDDED_VERSION 1u
#define GD_EMBEDDED_BYTES 648010u

/*
 * Immutable canonical image.
 * Borrowed for the lifetime of the loaded binary.
 * No filesystem, allocator or mutable global dependency.
 */
const uint8_t *gd_embedded_image_v1(void);
size_t gd_embedded_image_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
