#include "sprite.h"
#include "image.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(vk_sprite_draw) == 36 && offsetof(vk_sprite_draw, source) == 16 &&
               offsetof(vk_sprite_draw, tint) == 32,
               "Sprite instance attributes must match position, source and packed color");

static bool allocate(const vk_sprites *s, VkMemoryRequirements req,
                     VkMemoryPropertyFlags flags, VkDeviceMemory *out);

static bool create_instance_buffer(vk_sprites *s, uint32_t capacity) {
    const VkDeviceSize bytes = (VkDeviceSize)capacity * sizeof(vk_sprite_draw);
    const VkBufferCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes, .usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
    };
    if (vkCreateBuffer(s->device, &info, NULL, &s->instance_buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(s->device, s->instance_buffer, &req);
    const VkMemoryPropertyFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    if (!allocate(s, req, flags, &s->instance_memory) ||
        vkBindBufferMemory(s->device, s->instance_buffer, s->instance_memory, 0) != VK_SUCCESS) return false;
    void *mapped;
    if (vkMapMemory(s->device, s->instance_memory, 0, bytes, 0, &mapped) != VK_SUCCESS) return false;
    s->instances = mapped;
    return true;
}

static VkShaderModule read_shader(VkDevice device, const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return VK_NULL_HANDLE;
    VkShaderModule module = VK_NULL_HANDLE;
    if (fseek(f, 0, SEEK_END) == 0) {
        const long size = ftell(f);
        if (size >= 20 && size <= 65536 && size % 4 == 0 && fseek(f, 0, SEEK_SET) == 0) {
            uint32_t *data = malloc((size_t)size);
            if (data && fread(data, 1, (size_t)size, f) == (size_t)size && data[0] == UINT32_C(0x07230203)) {
                const VkShaderModuleCreateInfo info = {
                    .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = (size_t)size, .pCode = data,
                };
                if (vkCreateShaderModule(device, &info, NULL, &module) != VK_SUCCESS) module = VK_NULL_HANDLE;
            }
            free(data);
        }
    }
    fclose(f);
    return module;
}

static void drop_texture(vk_sprites *s, vk_sprite_texture *t) {
    if (t->set) vkFreeDescriptorSets(s->device, s->descriptors, 1, &t->set);
    if (t->view) vkDestroyImageView(s->device, t->view, NULL);
    if (t->image) vkDestroyImage(s->device, t->image, NULL);
    if (t->memory) vkFreeMemory(s->device, t->memory, NULL);
    *t = (vk_sprite_texture){0};
}

void vk_sprites_drop_pipeline(vk_sprites *s) {
    if (s->pipeline) vkDestroyPipeline(s->device, s->pipeline, NULL);
    s->pipeline = VK_NULL_HANDLE;
}

void vk_sprites_destroy(vk_sprites *s) {
    vk_sprites_drop_pipeline(s);
    for (unsigned i = 0; i < vk_sprite_limit; ++i) drop_texture(s, &s->textures[i]);
    if (s->descriptors) vkDestroyDescriptorPool(s->device, s->descriptors, NULL);
    if (s->layout) vkDestroyPipelineLayout(s->device, s->layout, NULL);
    if (s->descriptor_layout) vkDestroyDescriptorSetLayout(s->device, s->descriptor_layout, NULL);
    if (s->sampler) vkDestroySampler(s->device, s->sampler, NULL);
    if (s->vert) vkDestroyShaderModule(s->device, s->vert, NULL);
    if (s->frag) vkDestroyShaderModule(s->device, s->frag, NULL);
    if (s->instances) vkUnmapMemory(s->device, s->instance_memory);
    if (s->instance_buffer) vkDestroyBuffer(s->device, s->instance_buffer, NULL);
    if (s->instance_memory) vkFreeMemory(s->device, s->instance_memory, NULL);
    *s = (vk_sprites){0};
}

bool vk_sprites_init(vk_sprites *s, VkDevice device, VkPhysicalDevice physical, VkQueue queue,
                     uint32_t family, uint32_t max_draws, const char *vert, const char *frag) {
    s->device = device;
    s->queue = queue;
    s->queue_family = family;
    vkGetPhysicalDeviceMemoryProperties(physical, &s->memory);
    s->vert = read_shader(device, vert);
    s->frag = read_shader(device, frag);
    if (!s->vert || !s->frag) return false;
    const VkDescriptorSetLayoutBinding binding = {0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, NULL};
    const VkDescriptorSetLayoutCreateInfo descriptor = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO, .bindingCount = 1, .pBindings = &binding,
    };
    if (vkCreateDescriptorSetLayout(device, &descriptor, NULL, &s->descriptor_layout) != VK_SUCCESS) return false;
    const VkPipelineLayoutCreateInfo layout = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
        .setLayoutCount = 1, .pSetLayouts = &s->descriptor_layout,
    };
    const VkDescriptorPoolSize count = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, vk_sprite_limit};
    const VkDescriptorPoolCreateInfo pool = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO, .flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT,
        .maxSets = vk_sprite_limit, .poolSizeCount = 1, .pPoolSizes = &count,
    };
    const VkSamplerCreateInfo sampler = {
        .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO, .magFilter = VK_FILTER_NEAREST, .minFilter = VK_FILTER_NEAREST,
        .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST, .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
        .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE, .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
    };
    return vkCreatePipelineLayout(device, &layout, NULL, &s->layout) == VK_SUCCESS &&
           vkCreateDescriptorPool(device, &pool, NULL, &s->descriptors) == VK_SUCCESS &&
           vkCreateSampler(device, &sampler, NULL, &s->sampler) == VK_SUCCESS &&
           create_instance_buffer(s, max_draws);
}

bool vk_sprites_rebuild_pipeline(vk_sprites *s, VkRenderPass pass) {
    if (!s->layout) return true; /* Sprite support not requested. */
    const VkPipelineShaderStageCreateInfo stages[] = {
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT, .module = s->vert, .pName = "main"},
        {.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT, .module = s->frag, .pName = "main"},
    };
    const VkVertexInputBindingDescription binding = {0, sizeof(vk_sprite_draw), VK_VERTEX_INPUT_RATE_INSTANCE};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(vk_sprite_draw, destination)},
        {1, 0, VK_FORMAT_R32G32B32A32_SINT, offsetof(vk_sprite_draw, source)},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(vk_sprite_draw, tint)},
    };
    const VkPipelineVertexInputStateCreateInfo input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
        .vertexBindingDescriptionCount = 1, .pVertexBindingDescriptions = &binding,
        .vertexAttributeDescriptionCount = sizeof(attributes) / sizeof(*attributes), .pVertexAttributeDescriptions = attributes,
    };
    const VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    const VkDynamicState states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    const VkPipelineDynamicStateCreateInfo dynamic = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO, .dynamicStateCount = 2, .pDynamicStates = states,
    };
    const VkPipelineViewportStateCreateInfo viewport = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO, .viewportCount = 1, .scissorCount = 1,
    };
    const VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1,
    };
    const VkPipelineMultisampleStateCreateInfo samples = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineColorBlendAttachmentState alpha = {
        .blendEnable = VK_TRUE, .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
        .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, .colorBlendOp = VK_BLEND_OP_ADD,
        .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE, .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
        .alphaBlendOp = VK_BLEND_OP_ADD,
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &alpha,
    };
    const VkGraphicsPipelineCreateInfo pipeline = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = stages,
        .pVertexInputState = &input, .pInputAssemblyState = &assembly, .pViewportState = &viewport,
        .pRasterizationState = &raster, .pMultisampleState = &samples, .pColorBlendState = &blend,
        .pDynamicState = &dynamic, .layout = s->layout, .renderPass = pass,
    };
    return vkCreateGraphicsPipelines(s->device, VK_NULL_HANDLE, 1, &pipeline, NULL, &s->pipeline) == VK_SUCCESS;
}

static bool allocate(const vk_sprites *s, VkMemoryRequirements req, VkMemoryPropertyFlags flags, VkDeviceMemory *out) {
    for (uint32_t i = 0; i < s->memory.memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (UINT32_C(1) << i)) || (s->memory.memoryTypes[i].propertyFlags & flags) != flags) continue;
        const VkMemoryAllocateInfo info = {.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = i};
        return vkAllocateMemory(s->device, &info, NULL, out) == VK_SUCCESS;
    }
    return false;
}

static bool upload(const vk_sprites *s, VkImage image, VkExtent3D size, const uint8_t *pixels) {
    const VkDevice device = s->device;
    const size_t bytes = (size_t)size.width * size.height * 4;
    VkBuffer buffer = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkCommandPool pool = VK_NULL_HANDLE;
    bool ok = false;
    const VkBufferCreateInfo buffer_info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes, .usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
    };
    if (vkCreateBuffer(device, &buffer_info, NULL, &buffer) != VK_SUCCESS) goto cleanup;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(device, buffer, &req);
    if (!allocate(s, req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &memory) ||
        vkBindBufferMemory(device, buffer, memory, 0) != VK_SUCCESS) goto cleanup;
    void *mapped;
    if (vkMapMemory(device, memory, 0, bytes, 0, &mapped) != VK_SUCCESS) goto cleanup;
    memcpy(mapped, pixels, bytes);
    vkUnmapMemory(device, memory);
    const VkCommandPoolCreateInfo pool_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT,
        .queueFamilyIndex = s->queue_family,
    };
    if (vkCreateCommandPool(device, &pool_info, NULL, &pool) != VK_SUCCESS) goto cleanup;
    const VkCommandBufferAllocateInfo cmd_info = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1,
    };
    VkCommandBuffer cmd;
    const VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (vkAllocateCommandBuffers(device, &cmd_info, &cmd) != VK_SUCCESS || vkBeginCommandBuffer(cmd, &begin) != VK_SUCCESS) goto cleanup;
    VkImageMemoryBarrier barrier = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
    const VkBufferImageCopy copy = {.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = size};
    vkCmdCopyBufferToImage(cmd, buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy);
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, NULL, 0, NULL, 1, &barrier);
    const VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &cmd};
    ok = vkEndCommandBuffer(cmd) == VK_SUCCESS && vkQueueSubmit(s->queue, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
         vkQueueWaitIdle(s->queue) == VK_SUCCESS;
cleanup:
    if (pool) vkDestroyCommandPool(device, pool, NULL);
    if (buffer) vkDestroyBuffer(device, buffer, NULL);
    if (memory) vkFreeMemory(device, memory, NULL);
    return ok;
}

static bool create_texture(vk_sprites *s, vk_sprite_texture *t, VkExtent3D size, const uint8_t *pixels) {
    const VkImageCreateInfo image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .extent = size, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL, .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
    };
    if (vkCreateImage(s->device, &image, NULL, &t->image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(s->device, t->image, &req);
    if (!allocate(s, req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &t->memory) ||
        vkBindImageMemory(s->device, t->image, t->memory, 0) != VK_SUCCESS || !upload(s, t->image, size, pixels)) return false;
    const VkImageViewCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = t->image, .viewType = VK_IMAGE_VIEW_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    const VkDescriptorSetAllocateInfo set = {
        .sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO, .descriptorPool = s->descriptors,
        .descriptorSetCount = 1, .pSetLayouts = &s->descriptor_layout,
    };
    if (vkCreateImageView(s->device, &view, NULL, &t->view) != VK_SUCCESS || vkAllocateDescriptorSets(s->device, &set, &t->set) != VK_SUCCESS) return false;
    const VkDescriptorImageInfo descriptor = {s->sampler, t->view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    const VkWriteDescriptorSet write = {
        .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET, .dstSet = t->set, .descriptorCount = 1,
        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, .pImageInfo = &descriptor,
    };
    vkUpdateDescriptorSets(s->device, 1, &write, 0, NULL);
    return true;
}

int64_t vk_sprites_load_texture(vk_sprites *s, const char *path) {
    if (!s->layout || s->last_id == INT64_MAX) return 0;
    for (unsigned i = 0; i < vk_sprite_limit; ++i) {
        vk_sprite_texture *t = &s->textures[i];
        if (t->id) continue;
        uint32_t w, h;
        uint8_t *pixels = rn_texture_read_rgba(path, &w, &h);
        if (!pixels) return 0;
        const bool ok = create_texture(s, t, (VkExtent3D){w, h, 1}, pixels);
        free(pixels);
        if (!ok) { drop_texture(s, t); return 0; }
        t->width = w;
        t->height = h;
        t->id = ++s->last_id;
        return t->id;
    }
    return 0;
}

bool vk_sprites_release(vk_sprites *s, int64_t id) {
    if (id <= 0) return false;
    for (unsigned i = 0; i < vk_sprite_limit; ++i) {
        if (s->textures[i].id != id) continue;
        if (vkQueueWaitIdle(s->queue) != VK_SUCCESS) return false;
        drop_texture(s, &s->textures[i]);
        return true;
    }
    return false;
}

const vk_sprite_texture *vk_sprites_lookup(const vk_sprites *s, int64_t id) {
    if (id > 0) {
        for (unsigned i = 0; i < vk_sprite_limit; ++i) {
            if (s->textures[i].id == id) return &s->textures[i];
        }
    }
    return NULL;
}

void vk_sprites_bind(const vk_sprites *s, VkCommandBuffer cmd, VkRect2D canvas) {
    const VkViewport viewport = {(float)canvas.offset.x, (float)canvas.offset.y,
                                 (float)canvas.extent.width, (float)canvas.extent.height, 0, 1};
    const VkDeviceSize offset = 0;
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->pipeline);
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &canvas);
    vkCmdBindVertexBuffers(cmd, 0, 1, &s->instance_buffer, &offset);
}

void vk_sprites_draw_batch(const vk_sprites *s, VkCommandBuffer cmd, VkDescriptorSet set,
                           uint32_t first_instance, uint32_t count) {
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, s->layout, 0, 1, &set, 0, NULL);
    vkCmdDraw(cmd, 6, count, 0, first_instance);
}
