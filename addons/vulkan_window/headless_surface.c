/* Test only: run the same acquire/draw/present path without an OS window. */
#include "surface.h"

static VkExtent2D extent;

bool rn_vk_platform_open(int width, int height, const char *title) {
    (void)title;
    rn_vk_platform_resize(width, height);
    return true;
}

void rn_vk_platform_close(void) {}

const char *const *rn_vk_platform_extensions(uint32_t *count) {
    static const char *const names[] = {VK_KHR_SURFACE_EXTENSION_NAME, VK_EXT_HEADLESS_SURFACE_EXTENSION_NAME};
    *count = 2;
    return names;
}

VkResult rn_vk_platform_surface(VkInstance instance, VkSurfaceKHR *surface) {
    const PFN_vkCreateHeadlessSurfaceEXT create =
        (PFN_vkCreateHeadlessSurfaceEXT)vkGetInstanceProcAddr(instance, "vkCreateHeadlessSurfaceEXT");
    if (!create) return VK_ERROR_EXTENSION_NOT_PRESENT;
    const VkHeadlessSurfaceCreateInfoEXT info = {.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT};
    return create(instance, &info, NULL, surface);
}

VkExtent2D rn_vk_platform_extent(void) { return extent; }
bool rn_vk_platform_poll(void) { return true; }
bool rn_vk_platform_key(int64_t key) { (void)key; return false; }
void rn_vk_platform_resize(int width, int height) { extent = (VkExtent2D){(uint32_t)width, (uint32_t)height}; }
