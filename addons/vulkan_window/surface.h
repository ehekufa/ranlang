#ifndef RAN_VK_SURFACE_H
#define RAN_VK_SURFACE_H

#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

bool rn_vk_platform_open(int width, int height, const char *title);
void rn_vk_platform_close(void);
const char *const *rn_vk_platform_extensions(uint32_t *count);
VkResult rn_vk_platform_surface(VkInstance instance, VkSurfaceKHR *surface);
VkExtent2D rn_vk_platform_extent(void);
bool rn_vk_platform_poll(void);
bool rn_vk_platform_key(int64_t key);
void rn_vk_platform_resize(int width, int height);

#endif
