#include "sprite_probe.h"

#include <inttypes.h>
#include <stdio.h>

enum { sample_count = 21, sample_bytes = sample_count * 4 };

bool vk_sprite_probe_batches(uint32_t sprites, uint32_t batches) {
    if (sprites == 1022 && batches == 5) return true;
    fprintf(stderr, "Vulkan sprite probe: expected 1022 sprites in five draws; got %" PRIu32 " in %" PRIu32 "\n",
            sprites, batches);
    return false;
}

bool vk_sprite_probe_init(vk_sprite_probe *p, VkDevice device, VkPhysicalDevice physical) {
    const VkBufferCreateInfo buffer = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = sample_bytes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    if (vkCreateBuffer(device, &buffer, NULL, &p->buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    VkPhysicalDeviceMemoryProperties properties;
    vkGetBufferMemoryRequirements(device, p->buffer, &req);
    vkGetPhysicalDeviceMemoryProperties(physical, &properties);
    const VkMemoryPropertyFlags flags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (UINT32_C(1) << i)) || (properties.memoryTypes[i].propertyFlags & flags) != flags) continue;
        const VkMemoryAllocateInfo info = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = i,
        };
        return vkAllocateMemory(device, &info, NULL, &p->memory) == VK_SUCCESS &&
               vkBindBufferMemory(device, p->buffer, p->memory, 0) == VK_SUCCESS;
    }
    return false;
}

void vk_sprite_probe_destroy(const vk_sprite_probe *p, VkDevice device) {
    if (p->buffer) vkDestroyBuffer(device, p->buffer, NULL);
    if (p->memory) vkFreeMemory(device, p->memory, NULL);
}

void vk_sprite_probe_copy(const vk_sprite_probe *p, VkCommandBuffer cmd, VkImage image,
                          VkRect2D canvas, uint32_t width, uint32_t height) {
    VkImageMemoryBarrier layout = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT, .oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
        .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .image = image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        0, 0, NULL, 0, NULL, 1, &layout);
    /* Text samples check the A stencil, the space advance, the mirrored
     * top bar of Я, the positions of Ё and ё, and a cyan A in the same batch. */
    static const uint32_t at[sample_count][2] = {
        {29,35}, {30,35}, {45,35}, {58,35}, {59,35}, {75,35}, {5,70}, {15,70}, {105,65}, {134,35}, {149,35}, {130,87},
        {52,62}, {54,62}, {66,62}, {76,62}, {78,62}, {52,78}, {54,78}, {66,78}, {90,78},
    };
    VkBufferImageCopy copies[sample_count];
    for (unsigned i = 0; i < sample_count; ++i) {
        const int32_t x = canvas.offset.x + (int32_t)((uint64_t)at[i][0] * canvas.extent.width / width);
        const int32_t y = canvas.offset.y + (int32_t)((uint64_t)at[i][1] * canvas.extent.height / height);
        copies[i] = (VkBufferImageCopy){.bufferOffset = i * 4, .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
                                       .imageOffset = {x, y, 0}, .imageExtent = {1, 1, 1}};
    }
    vkCmdCopyImageToBuffer(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, p->buffer, sample_count, copies);
    layout.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    layout.dstAccessMask = 0;
    layout.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    layout.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    const VkBufferMemoryBarrier host = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER, .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_HOST_READ_BIT, .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .buffer = p->buffer, .size = VK_WHOLE_SIZE,
    };
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                        0, 0, NULL, 1, &host, 1, &layout);
}

bool vk_sprite_probe_check(const vk_sprite_probe *p, VkDevice device, VkFormat format) {
    void *mapped;
    if (vkMapMemory(device, p->memory, 0, sample_bytes, 0, &mapped) != VK_SUCCESS) return false;
    const bool bgra = format == VK_FORMAT_B8G8R8A8_UNORM || format == VK_FORMAT_B8G8R8A8_SRGB;
    const bool srgb = format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
    const uint8_t half = srgb ? 188 : 128; /* 50% linear white over black. */
    const uint8_t quarter = srgb ? 137 : 64; /* (128/255)^2, within one code value. */
    const uint8_t three_quarters = srgb ? 224 : 191;
    const uint8_t expected[sample_count][3] = {
        {0,0,0}, {0,0,0}, {half,half,half}, {0,255,0}, {255,0,0}, {0,0,half}, {half,half,half}, {0,255,0}, {255,0,0},
        {quarter,three_quarters,quarter}, {255,0,0}, {0,255,0},
        {0,0,0}, {255,255,255}, {0,0,0}, {0,0,0}, {255,255,255}, {0,0,0}, {255,255,255}, {255,255,255}, {0,255,255},
    };
    const uint8_t *pixels = mapped;
    bool matched = true;
    for (unsigned i = 0; i < sample_count; ++i) {
        const uint8_t rgb[] = {pixels[i * 4 + (bgra ? 2 : 0)], pixels[i * 4 + 1], pixels[i * 4 + (bgra ? 0 : 2)]};
        for (unsigned c = 0; c < 3; ++c) {
            const int diff = (int)rgb[c] - expected[i][c];
            if (diff < -1 || diff > 1) {
                fprintf(stderr, "Vulkan sprite probe: sample %u, channel %u: got %u, expected %u\n",
                        i, c, (unsigned)rgb[c], (unsigned)expected[i][c]);
                matched = false;
            }
        }
    }
    vkUnmapMemory(device, p->memory);
    return matched;
}
