#include "render.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

static VkShaderModule read_shader(VkDevice device, const char *path) {
    FILE *file = fopen(path, "rb");
    if (!file) return VK_NULL_HANDLE;
    VkShaderModule shader = VK_NULL_HANDLE;
    if (fseek(file, 0, SEEK_END) == 0) {
        const long length = ftell(file);
        if (length >= 20 && length <= 65536 && length % 4 == 0 && fseek(file, 0, SEEK_SET) == 0) {
            uint32_t *code = malloc((size_t)length);
            if (code && fread(code, 1, (size_t)length, file) == (size_t)length) {
                const VkShaderModuleCreateInfo info = {
                    .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO,
                    .codeSize = (size_t)length, .pCode = code,
                };
                if (vkCreateShaderModule(device, &info, NULL, &shader) != VK_SUCCESS) shader = VK_NULL_HANDLE;
            }
            free(code);
        }
    }
    fclose(file);
    return shader;
}

static bool color_target(mesh_renderer *r, VkDevice device, VkPhysicalDevice physical) {
    const VkImageCreateInfo image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D,
        .format = VK_FORMAT_R8G8B8A8_UNORM, .extent = {side, side, 1}, .mipLevels = 1, .arrayLayers = 1,
        .samples = VK_SAMPLE_COUNT_1_BIT, .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
        .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateImage(device, &image, NULL, &r->image) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    VkPhysicalDeviceMemoryProperties memory;
    vkGetImageMemoryRequirements(device, r->image, &req);
    vkGetPhysicalDeviceMemoryProperties(physical, &memory);
    uint32_t index = 0;
    for (; index < memory.memoryTypeCount; ++index) {
        if ((req.memoryTypeBits & (UINT32_C(1) << index)) &&
            (memory.memoryTypes[index].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) break;
    }
    if (index == memory.memoryTypeCount) return false;
    const VkMemoryAllocateInfo alloc = {
        .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = index,
    };
    if (vkAllocateMemory(device, &alloc, NULL, &r->memory) != VK_SUCCESS ||
        vkBindImageMemory(device, r->image, r->memory, 0) != VK_SUCCESS) return false;
    const VkImageViewCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = r->image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = VK_FORMAT_R8G8B8A8_UNORM,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    return vkCreateImageView(device, &view, NULL, &r->view) == VK_SUCCESS;
}

static bool make_pass(mesh_renderer *r, VkDevice device) {
    const VkAttachmentDescription attachment = {
        .format = VK_FORMAT_R8G8B8A8_UNORM, .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED, .finalLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
    };
    const VkAttachmentReference color = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &color,
    };
    const VkSubpassDependency dependencies[] = {
        { .srcSubpass = VK_SUBPASS_EXTERNAL, .dstSubpass = 0,
          .srcStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT, .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
          .srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT, .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT },
        { .srcSubpass = 0, .dstSubpass = VK_SUBPASS_EXTERNAL,
          .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, .dstStageMask = VK_PIPELINE_STAGE_TRANSFER_BIT,
          .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT },
    };
    const VkRenderPassCreateInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &attachment,
        .subpassCount = 1, .pSubpasses = &subpass, .dependencyCount = 2, .pDependencies = dependencies,
    };
    if (vkCreateRenderPass(device, &pass, NULL, &r->pass) != VK_SUCCESS) return false;
    const VkFramebufferCreateInfo fb = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = r->pass,
        .attachmentCount = 1, .pAttachments = &r->view, .width = side, .height = side, .layers = 1,
    };
    return vkCreateFramebuffer(device, &fb, NULL, &r->framebuffer) == VK_SUCCESS;
}

static bool make_pipeline(mesh_renderer *r, VkDevice device, VkShaderModule vert, VkShaderModule frag) {
    const VkPipelineShaderStageCreateInfo shaders[] = {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_VERTEX_BIT,
          .module = vert, .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = frag, .pName = "main" },
    };
    const VkVertexInputBindingDescription binding = {0, RN_STAGE_VERTEX_STRIDE, VK_VERTEX_INPUT_RATE_VERTEX};
    const VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R8G8B8A8_SNORM, 0}, {1, 0, VK_FORMAT_R8G8B8A8_UNORM, 4},
        {2, 0, VK_FORMAT_R8G8B8A8_UNORM, 0}, /* UV in .zw; XY uses the signed interpretation above. */
    };
    const VkPipelineVertexInputStateCreateInfo input = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO, .vertexBindingDescriptionCount = 1,
        .pVertexBindingDescriptions = &binding, .vertexAttributeDescriptionCount = 3, .pVertexAttributeDescriptions = attributes,
    };
    const VkPipelineInputAssemblyStateCreateInfo assembly = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO, .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,
    };
    const VkViewport viewport = {0, 0, side, side, 0, 1};
    const VkRect2D scissor = {{0, 0}, {side, side}};
    const VkPipelineViewportStateCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
        .viewportCount = 1, .pViewports = &viewport, .scissorCount = 1, .pScissors = &scissor,
    };
    const VkPipelineRasterizationStateCreateInfo raster = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO, .polygonMode = VK_POLYGON_MODE_FILL,
        .cullMode = VK_CULL_MODE_NONE, .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE, .lineWidth = 1.0f,
    };
    const VkPipelineMultisampleStateCreateInfo sampling = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO, .rasterizationSamples = VK_SAMPLE_COUNT_1_BIT,
    };
    const VkPipelineColorBlendAttachmentState write = {
        .colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT,
    };
    const VkPipelineColorBlendStateCreateInfo blend = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO, .attachmentCount = 1, .pAttachments = &write,
    };
    const VkPipelineLayoutCreateInfo layout = {
        .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO, .setLayoutCount = 1, .pSetLayouts = &r->texture_layout,
    };
    if (vkCreatePipelineLayout(device, &layout, NULL, &r->layout) != VK_SUCCESS) return false;
    const VkGraphicsPipelineCreateInfo pipeline = {
        .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO, .stageCount = 2, .pStages = shaders,
        .pVertexInputState = &input, .pInputAssemblyState = &assembly, .pViewportState = &view,
        .pRasterizationState = &raster, .pMultisampleState = &sampling, .pColorBlendState = &blend,
        .layout = r->layout, .renderPass = r->pass,
    };
    return vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline, NULL, &r->pipeline) == VK_SUCCESS;
}

bool mesh_renderer_init(mesh_renderer *r, VkDevice device, VkPhysicalDevice physical,
                        const char *vertex_path, const char *fragment_path) {
    if (!color_target(r, device, physical) || !make_pass(r, device) || !mesh_texture_layout(r, device)) return false;
    const VkShaderModule vert = read_shader(device, vertex_path);
    const VkShaderModule frag = read_shader(device, fragment_path);
    const bool ok = vert && frag && make_pipeline(r, device, vert, frag);
    if (vert) vkDestroyShaderModule(device, vert, NULL);
    if (frag) vkDestroyShaderModule(device, frag, NULL);
    return ok;
}

void mesh_renderer_draw(const mesh_renderer *r, VkCommandBuffer cmd, VkBuffer mesh,
                        VkDescriptorSet texture, VkBuffer readback, const rn_stage_scene *scene) {
    const VkClearValue black = {.color.float32 = {0, 0, 0, 1}};
    const VkRenderPassBeginInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = r->pass, .framebuffer = r->framebuffer,
        .renderArea = {{0, 0}, {side, side}}, .clearValueCount = 1, .pClearValues = &black,
    };
    vkCmdBeginRenderPass(cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->pipeline);
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, r->layout, 0, 1, &texture, 0, NULL);
    const VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &mesh, &offset);
    if (scene->indices) vkCmdBindIndexBuffer(cmd, mesh, scene->vertex_bytes, VK_INDEX_TYPE_UINT32);
    for (uint32_t i = 0; i < scene->mesh_count; ++i) {
        uint32_t first, count;
        if (!rn_stage_scene_draw_range(scene, i, &first, &count)) continue;
        if (!scene->indices) vkCmdDraw(cmd, count, 1, first, 0);
        else {
            uint32_t first_index, index_count;
            if (rn_stage_scene_index_range(scene, i, &first_index, &index_count)) {
                vkCmdDrawIndexed(cmd, index_count, 1, first_index, (int32_t)first, 0);
            }
        }
    }
    vkCmdEndRenderPass(cmd);
    const VkBufferImageCopy region = { .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}, .imageExtent = {side, side, 1} };
    vkCmdCopyImageToBuffer(cmd, r->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, readback, 1, &region);
    const VkBufferMemoryBarrier host = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer = readback, .size = VK_WHOLE_SIZE,
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                        0, 0, NULL, 1, &host, 0, NULL);
}

void mesh_renderer_drop(mesh_renderer *r, VkDevice device) {
    if (r->pipeline) vkDestroyPipeline(device, r->pipeline, NULL);
    if (r->layout) vkDestroyPipelineLayout(device, r->layout, NULL);
    if (r->sampler) vkDestroySampler(device, r->sampler, NULL);
    if (r->texture_layout) vkDestroyDescriptorSetLayout(device, r->texture_layout, NULL);
    if (r->framebuffer) vkDestroyFramebuffer(device, r->framebuffer, NULL);
    if (r->pass) vkDestroyRenderPass(device, r->pass, NULL);
    if (r->view) vkDestroyImageView(device, r->view, NULL);
    if (r->image) vkDestroyImage(device, r->image, NULL);
    if (r->memory) vkFreeMemory(device, r->memory, NULL);
}
