#ifndef RAN_AMBER_DEMO_RENDER_H
#define RAN_AMBER_DEMO_RENDER_H
#include "amber_stage_image.h"

#include <stdbool.h>
#include <vulkan/vulkan.h>

enum { side = 64, frame_bytes = side * side * 4 };

typedef struct {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkRenderPass pass;
    VkFramebuffer framebuffer;
    VkPipelineLayout layout;
    VkPipeline pipeline;
    VkDescriptorSetLayout texture_layout;
    VkSampler sampler;
} mesh_renderer;

typedef struct {
    VkImage image;
    VkDeviceMemory memory;
    VkImageView view;
    VkDescriptorPool pool;
    VkDescriptorSet set;
    VkDeviceSize allocation;
} mesh_texture;

bool mesh_texture_layout(mesh_renderer *r, VkDevice device);
bool mesh_texture_create(mesh_texture *t, const mesh_renderer *r, VkDevice device,
                         const VkPhysicalDeviceMemoryProperties *memory, VkExtent3D extent);
void mesh_texture_copy(const mesh_texture *t, VkCommandBuffer cmd, VkBuffer staging,
                       VkDeviceSize offset, VkExtent3D extent);
void mesh_texture_drop(mesh_texture *t, VkDevice device);

bool mesh_renderer_init(mesh_renderer *r, VkDevice device, VkPhysicalDevice physical,
                        const char *vertex_path, const char *fragment_path);
void mesh_renderer_draw(const mesh_renderer *r, VkCommandBuffer cmd, VkBuffer mesh,
                        VkDescriptorSet texture, VkBuffer readback, const rn_stage_scene *scene);
void mesh_renderer_drop(mesh_renderer *r, VkDevice device);
#endif
