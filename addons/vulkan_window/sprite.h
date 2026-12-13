#ifndef RAN_VK_SPRITE_H
#define RAN_VK_SPRITE_H

#include <stdbool.h>
#include <stdint.h>
#include <vulkan/vulkan.h>

enum { vk_sprite_limit = 16 };

typedef struct {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkDescriptorSet set;
    int64_t id;
    uint32_t width, height;
} vk_sprite_texture;

typedef struct {
    float destination[4]; /* Normalized logical x0, y0, x1, y1. */
    int32_t source[4];    /* Half-open source rectangle in texels. */
    uint8_t tint[4];     /* Normalized RGBA vertex attribute, in byte order. */
} vk_sprite_draw;

typedef struct {
    VkDevice device;
    VkPhysicalDeviceMemoryProperties memory;
    VkQueue queue;
    uint32_t queue_family;
    VkShaderModule vert, frag;
    VkDescriptorSetLayout descriptor_layout;
    VkPipelineLayout layout;
    VkDescriptorPool descriptors;
    VkSampler sampler;
    VkPipeline pipeline;
    VkBuffer instance_buffer;
    VkDeviceMemory instance_memory;
    vk_sprite_draw *instances; /* Persistently mapped; write only after the frame fence. */
    int64_t last_id;
    vk_sprite_texture textures[vk_sprite_limit];
} vk_sprites;

bool vk_sprites_init(vk_sprites *s, VkDevice device, VkPhysicalDevice physical, VkQueue queue,
                     uint32_t family, uint32_t max_draws, const char *vert, const char *frag);
bool vk_sprites_rebuild_pipeline(vk_sprites *s, VkRenderPass pass);
void vk_sprites_drop_pipeline(vk_sprites *s);
void vk_sprites_destroy(vk_sprites *s);
int64_t vk_sprites_load_texture(vk_sprites *s, const char *path);
bool vk_sprites_release(vk_sprites *s, int64_t id);
const vk_sprite_texture *vk_sprites_lookup(const vk_sprites *s, int64_t id);
void vk_sprites_bind(const vk_sprites *s, VkCommandBuffer cmd, VkRect2D canvas);
void vk_sprites_draw_batch(const vk_sprites *s, VkCommandBuffer cmd, VkDescriptorSet set,
                           uint32_t first_instance, uint32_t count);

#endif
