#ifndef RAN_VK_SPRITE_PROBE_H
#define RAN_VK_SPRITE_PROBE_H

/* Only linked by --smoke / --headless-smoke. */
#include "surface.h"

typedef struct {
    VkBuffer buffer;
    VkDeviceMemory memory;
} vk_sprite_probe;

bool vk_sprite_probe_batches(uint32_t sprites, uint32_t batches);
bool vk_sprite_probe_init(vk_sprite_probe *p, VkDevice device, VkPhysicalDevice physical);
void vk_sprite_probe_destroy(const vk_sprite_probe *p, VkDevice device);
void vk_sprite_probe_copy(const vk_sprite_probe *p, VkCommandBuffer cmd, VkImage image,
                          VkRect2D canvas, uint32_t width, uint32_t height);
bool vk_sprite_probe_check(const vk_sprite_probe *p, VkDevice device, VkFormat format);

#endif
