#ifndef RAN_VK_OFFSCREEN_H
#define RAN_VK_OFFSCREEN_H
#include <stddef.h>
#include <stdint.h>

/* Optional synchronous RGBA8 target. Shares the rectangle/sprite draw list
 * with the window renderer but requires no Vulkan presentation extensions. */
int64_t rn_vk_offscreen_open(int64_t width, int64_t height);
int64_t rn_vk_offscreen_read(void *pixels, size_t row_stride);
#endif
