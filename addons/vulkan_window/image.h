#ifndef RAN_VK_IMAGE_H
#define RAN_VK_IMAGE_H

#include <stdint.h>

enum { rn_texture_max_side = 2048 };

/* Detect by signature; caller frees the tightly packed straight RGBA8 pixels.
 * On failure returns NULL and leaves the dimensions unchanged. */
uint8_t *rn_texture_read_rgba(const char *path, uint32_t *width, uint32_t *height);

#endif
