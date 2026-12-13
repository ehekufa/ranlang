#include "surface.h"
#include "sprite.h"
#ifdef RN_VK_OFFSCREEN
#include "offscreen.h"
#endif
#ifdef RN_VK_TEST_SPRITES
#include "sprite_probe.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __ANDROID__
#include <android/log.h>
#endif

enum { max_window_size = 8192, max_draws = 1024 };
enum { present_error = -1, present_skipped = 0, present_ok = 1 };

typedef struct {
    VkImageView view;
    VkFramebuffer framebuffer;
#ifdef RN_VK_TEST_SPRITES
    VkImage image;
#endif
    VkSemaphore ready; /* Indexed by swapchain image, not by CPU frame. */
} target;

typedef struct {
    uint32_t x, y, end_x, end_y, rgb;
} rectangle;

typedef struct {
    VkDescriptorSet texture; /* NULL denotes a flat rectangle. */
    union { rectangle rect; vk_sprite_draw sprite; } data;
} draw;

/* One window, one render thread, one graphics submission in flight. */
static struct {
    VkInstance instance;
    VkSurfaceKHR surface;
    VkPhysicalDevice physical;
    VkDevice device;
    VkQueue queue;
    uint32_t family;
    VkCommandPool pool;
    VkCommandBuffer cmd;
    VkSemaphore available;
    VkFence fence;
    VkSwapchainKHR swap;
    VkRenderPass pass;
    target *targets;
    uint32_t target_count;
    VkExtent2D extent, framebuffer;
    uint32_t logical_width, logical_height, background, count;
    draw draws[max_draws];
    vk_sprites sprites;
#ifdef RN_VK_OFFSCREEN
    VkImage color_image;
    VkDeviceMemory color_memory, read_memory;
    VkBuffer read_buffer;
    const uint8_t *read_mapped;
#endif
#ifdef RN_VK_TEST_SPRITES
    vk_sprite_probe probe;
    VkFormat probe_format;
#endif
    int64_t generation;
    bool open, recording, outdated, failed;
} g;

static bool checked(VkResult result, const char *what) {
    if (result == VK_SUCCESS) return true;
#ifdef __ANDROID__
    __android_log_print(ANDROID_LOG_WARN, "RanPong", "Vulkan: %s failed (%d)", what, (int)result);
#else
    fprintf(stderr, "Vulkan window: %s failed (%d)\n", what, (int)result);
#endif
    return false;
}

static void destroy_swapchain(void) {
    vk_sprites_drop_pipeline(&g.sprites);
    for (uint32_t i = 0; i < g.target_count; ++i) {
        const target *t = &g.targets[i];
        if (t->framebuffer) vkDestroyFramebuffer(g.device, t->framebuffer, NULL);
        if (t->view) vkDestroyImageView(g.device, t->view, NULL);
        if (t->ready) vkDestroySemaphore(g.device, t->ready, NULL);
    }
    free(g.targets);
    if (g.pass) vkDestroyRenderPass(g.device, g.pass, NULL);
    if (g.swap) vkDestroySwapchainKHR(g.device, g.swap, NULL);
    g.targets = NULL;
    g.target_count = 0;
    g.pass = VK_NULL_HANDLE;
    g.swap = VK_NULL_HANDLE;
}

int64_t rn_vk_window_close(void) {
    if (g.device) {
        vkDeviceWaitIdle(g.device);
        destroy_swapchain();
        vk_sprites_destroy(&g.sprites);
#ifdef RN_VK_OFFSCREEN
        if (g.read_mapped) vkUnmapMemory(g.device, g.read_memory);
        if (g.read_buffer) vkDestroyBuffer(g.device, g.read_buffer, NULL);
        if (g.read_memory) vkFreeMemory(g.device, g.read_memory, NULL);
        if (g.color_image) vkDestroyImage(g.device, g.color_image, NULL);
        if (g.color_memory) vkFreeMemory(g.device, g.color_memory, NULL);
#endif
#ifdef RN_VK_TEST_SPRITES
        vk_sprite_probe_destroy(&g.probe, g.device);
#endif
        if (g.fence) vkDestroyFence(g.device, g.fence, NULL);
        if (g.available) vkDestroySemaphore(g.device, g.available, NULL);
        if (g.pool) vkDestroyCommandPool(g.device, g.pool, NULL);
        vkDestroyDevice(g.device, NULL);
    }
    if (g.surface) vkDestroySurfaceKHR(g.instance, g.surface, NULL);
    if (g.instance) vkDestroyInstance(g.instance, NULL);
    rn_vk_platform_close();
    memset(&g, 0, sizeof g);
    return 1;
}

static bool has_swapchain(VkPhysicalDevice device) {
    uint32_t count = 0;
    if (vkEnumerateDeviceExtensionProperties(device, NULL, &count, NULL) != VK_SUCCESS || !count) return false;
    VkExtensionProperties *extensions = calloc(count, sizeof *extensions);
    if (!extensions) return false;
    bool found = false;
    if (vkEnumerateDeviceExtensionProperties(device, NULL, &count, extensions) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count; ++i) {
            if (strcmp(extensions[i].extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) { found = true; break; }
        }
    }
    free(extensions);
    return found;
}

static bool select_device(void) {
    uint32_t count = 0;
    if (vkEnumeratePhysicalDevices(g.instance, &count, NULL) != VK_SUCCESS || !count) return false;
    VkPhysicalDevice *devices = calloc(count, sizeof *devices);
    if (!devices) return false;
    if (vkEnumeratePhysicalDevices(g.instance, &count, devices) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count && !g.physical; ++i) {
            if (g.surface && !has_swapchain(devices[i])) continue;
            if (!g.surface) {
                VkFormatProperties rgba;
                vkGetPhysicalDeviceFormatProperties(devices[i], VK_FORMAT_R8G8B8A8_UNORM, &rgba);
                if (!(rgba.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)) continue;
            }
            uint32_t families = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &families, NULL);
            if (!families) continue;
            VkQueueFamilyProperties *props = calloc(families, sizeof *props);
            if (!props) break;
            vkGetPhysicalDeviceQueueFamilyProperties(devices[i], &families, props);
            for (uint32_t j = 0; j < families; ++j) {
                VkBool32 can_present = VK_FALSE;
                if (props[j].queueCount && (props[j].queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                    (!g.surface || (vkGetPhysicalDeviceSurfaceSupportKHR(devices[i], j, g.surface, &can_present) == VK_SUCCESS && can_present))) {
                    g.physical = devices[i];
                    g.family = j;
                    break;
                }
            }
            free(props);
        }
    }
    free(devices);
    return g.physical != VK_NULL_HANDLE;
}

static bool create_device(void) {
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = g.family,
        .queueCount = 1, .pQueuePriorities = &priority,
    };
    const char *extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
    const VkDeviceCreateInfo device = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
        .enabledExtensionCount = g.surface ? 1 : 0, .ppEnabledExtensionNames = g.surface ? extensions : NULL,
    };
    if (!checked(vkCreateDevice(g.physical, &device, NULL, &g.device), "create device")) return false;
    vkGetDeviceQueue(g.device, g.family, 0, &g.queue);
    const VkCommandPoolCreateInfo pool = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = g.family,
    };
    if (!checked(vkCreateCommandPool(g.device, &pool, NULL, &g.pool), "create command pool")) return false;
    const VkCommandBufferAllocateInfo cmd = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g.pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1,
    };
    const VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    const VkFenceCreateInfo fence = {.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT};
    return checked(vkAllocateCommandBuffers(g.device, &cmd, &g.cmd), "allocate commands") &&
           checked(vkCreateSemaphore(g.device, &semaphore, NULL, &g.available), "create acquire semaphore") &&
           checked(vkCreateFence(g.device, &fence, NULL, &g.fence), "create frame fence");
}

static bool create_pass(VkFormat format) {
    const VkAttachmentDescription color = {
        .format = format, .samples = VK_SAMPLE_COUNT_1_BIT,
        .loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR, .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
        .stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE, .stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE,
        .initialLayout = VK_IMAGE_LAYOUT_UNDEFINED,
        .finalLayout = g.surface ? VK_IMAGE_LAYOUT_PRESENT_SRC_KHR : VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
    };
    const VkAttachmentReference ref = {0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};
    const VkSubpassDescription subpass = {
        .pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS, .colorAttachmentCount = 1, .pColorAttachments = &ref,
    };
    /* The acquire semaphore gates color output, including the layout transition. */
    const VkSubpassDependency dependency = {
        .srcSubpass = VK_SUBPASS_EXTERNAL, .dstSubpass = 0,
        .srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,
        .dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
    };
    const VkRenderPassCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, .attachmentCount = 1, .pAttachments = &color,
        .subpassCount = 1, .pSubpasses = &subpass, .dependencyCount = 1, .pDependencies = &dependency,
    };
    return checked(vkCreateRenderPass(g.device, &info, NULL, &g.pass), "create render pass");
}

static bool choose_format(VkSurfaceFormatKHR *format) {
    uint32_t count = 0;
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(g.physical, g.surface, &count, NULL) != VK_SUCCESS || !count) return false;
    VkSurfaceFormatKHR *formats = calloc(count, sizeof *formats);
    if (!formats) return false;
    bool found = false;
    if (vkGetPhysicalDeviceSurfaceFormatsKHR(g.physical, g.surface, &count, formats) == VK_SUCCESS) {
        static const VkFormat preferred[] = {VK_FORMAT_B8G8R8A8_UNORM, VK_FORMAT_R8G8B8A8_UNORM,
                                            VK_FORMAT_B8G8R8A8_SRGB, VK_FORMAT_R8G8B8A8_SRGB};
        for (size_t i = 0; i < sizeof preferred / sizeof *preferred && !found; ++i) {
            for (uint32_t j = 0; j < count; ++j) {
                if (formats[j].format == preferred[i] || formats[j].format == VK_FORMAT_UNDEFINED) {
                    VkFormatProperties features;
                    vkGetPhysicalDeviceFormatProperties(g.physical, preferred[i], &features);
                    if (!(features.optimalTilingFeatures & VK_FORMAT_FEATURE_COLOR_ATTACHMENT_BLEND_BIT)) continue;
                    *format = (VkSurfaceFormatKHR){preferred[i], formats[j].colorSpace};
                    found = true;
                    break;
                }
            }
        }
    }
    free(formats);
    return found;
}

static bool create_targets(VkFormat format, VkExtent2D extent) {
    uint32_t count = 0;
    if (!checked(vkGetSwapchainImagesKHR(g.device, g.swap, &count, NULL), "count swapchain images") || !count) return false;
    VkImage *images = calloc(count, sizeof *images);
    if (!images) return false;
    bool ok = false;
    if (!checked(vkGetSwapchainImagesKHR(g.device, g.swap, &count, images), "get swapchain images")) goto cleanup;
    g.targets = calloc(count, sizeof *g.targets);
    if (!g.targets) goto cleanup;
    g.target_count = count;
    const VkSemaphoreCreateInfo semaphore = {.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
    for (uint32_t i = 0; i < count; ++i) {
        target *t = &g.targets[i];
#ifdef RN_VK_TEST_SPRITES
        t->image = images[i];
#endif
        const VkImageViewCreateInfo view = {
            .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = images[i],
            .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format,
            .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
        };
        if (!checked(vkCreateImageView(g.device, &view, NULL, &t->view), "create swapchain image view")) goto cleanup;
        const VkFramebufferCreateInfo fb = {
            .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = g.pass,
            .attachmentCount = 1, .pAttachments = &t->view, .width = extent.width, .height = extent.height, .layers = 1,
        };
        if (!checked(vkCreateFramebuffer(g.device, &fb, NULL, &t->framebuffer), "create framebuffer") ||
            !checked(vkCreateSemaphore(g.device, &semaphore, NULL, &t->ready), "create present semaphore")) goto cleanup;
    }
    ok = true;
cleanup:
    free(images);
    return ok;
}

static uint32_t clamp_extent(uint32_t n, uint32_t low, uint32_t high) {
    return n < low ? low : (n > high ? high : n);
}

/* 1 ready, 0 minimized, -1 fatal. Only resize/close drain the device. */
static int refresh_swapchain(void) {
    const VkExtent2D fb = rn_vk_platform_extent();
    if (!fb.width || !fb.height) return present_skipped;
    if (g.swap && !g.outdated && fb.width == g.framebuffer.width && fb.height == g.framebuffer.height) return present_ok;
    VkSurfaceCapabilitiesKHR caps;
    if (!checked(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(g.physical, g.surface, &caps), "get surface capabilities")) return present_error;
    VkExtent2D extent = caps.currentExtent;
    if (extent.width == UINT32_MAX) {
        extent.width = clamp_extent(fb.width, caps.minImageExtent.width, caps.maxImageExtent.width);
        extent.height = clamp_extent(fb.height, caps.minImageExtent.height, caps.maxImageExtent.height);
    }
    if (!extent.width || !extent.height) return present_skipped;
    VkSurfaceFormatKHR format;
    if (!(caps.supportedUsageFlags & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT) || !choose_format(&format)) {
        fputs("Vulkan window: no compatible surface format or color attachment usage\n", stderr);
        return present_error;
    }
    if (g.swap && !checked(vkDeviceWaitIdle(g.device), "wait before resizing")) return present_error;
    destroy_swapchain();
    uint32_t count = caps.minImageCount;
    if (count < UINT32_MAX && (!caps.maxImageCount || count < caps.maxImageCount)) ++count;
    const VkCompositeAlphaFlagBitsKHR alpha = caps.supportedCompositeAlpha & (~caps.supportedCompositeAlpha + 1u);
    VkImageUsageFlags usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
#ifdef RN_VK_TEST_SPRITES
    usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    if ((caps.supportedUsageFlags & usage) != usage) {
        fputs("Vulkan window: the test requires swapchain readback\n", stderr);
        return present_error;
    }
    g.probe_format = format.format;
#endif
    VkSurfaceTransformFlagBitsKHR transform = caps.currentTransform;
#ifdef __ANDROID__
    /* Commands use the landscape View's coordinates, not a framebuffer
     * pre-rotated for the phone's natural display orientation. */
    if (caps.supportedTransforms & VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR) transform = VK_SURFACE_TRANSFORM_IDENTITY_BIT_KHR;
    __android_log_print(ANDROID_LOG_INFO, "RanPong", "Vulkan surface %ux%u transform=%u current=%u format=%d",
                        extent.width, extent.height, (unsigned)transform, (unsigned)caps.currentTransform, (int)format.format);
#endif
    const VkSwapchainCreateInfoKHR info = {
        .sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR, .surface = g.surface,
        .minImageCount = count, .imageFormat = format.format, .imageColorSpace = format.colorSpace,
        .imageExtent = extent, .imageArrayLayers = 1, .imageUsage = usage,
        .imageSharingMode = VK_SHARING_MODE_EXCLUSIVE, .preTransform = transform,
        .compositeAlpha = alpha, .presentMode = VK_PRESENT_MODE_FIFO_KHR, .clipped = VK_TRUE,
    };
    if (!checked(vkCreateSwapchainKHR(g.device, &info, NULL, &g.swap), "create swapchain") ||
        !create_pass(format.format) || !create_targets(format.format, extent)) return present_error;
    if (!vk_sprites_rebuild_pipeline(&g.sprites, g.pass)) {
        fputs("Vulkan window: could not recreate the sprite pipeline\n", stderr);
        return present_error;
    }
    g.extent = extent;
    g.framebuffer = fb;
    g.outdated = false;
    if (g.generation < INT64_MAX) ++g.generation;
    return present_ok;
}

#ifdef RN_VK_OFFSCREEN
static bool allocate_target_memory(VkMemoryRequirements req, VkMemoryPropertyFlags flags, VkDeviceMemory *out) {
    VkPhysicalDeviceMemoryProperties properties;
    vkGetPhysicalDeviceMemoryProperties(g.physical, &properties);
    for (uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (UINT32_C(1) << i)) ||
            (properties.memoryTypes[i].propertyFlags & flags) != flags) continue;
        const VkMemoryAllocateInfo alloc = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size, .memoryTypeIndex = i,
        };
        if (vkAllocateMemory(g.device, &alloc, NULL, out) == VK_SUCCESS) return true;
    }
    fputs("Vulkan window: compatible target memory not available\n", stderr);
    return false;
}

static bool create_offscreen_target(void) {
    const VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    const uint32_t w = g.extent.width, h = g.extent.height;
    const VkImageCreateInfo image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO, .imageType = VK_IMAGE_TYPE_2D, .format = format,
        .extent = {w, h, 1}, .mipLevels = 1, .arrayLayers = 1, .samples = VK_SAMPLE_COUNT_1_BIT,
        .tiling = VK_IMAGE_TILING_OPTIMAL,
        .usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
    };
    const VkDeviceSize bytes = (VkDeviceSize)w * h * 4;
    const VkBufferCreateInfo buffer = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = bytes, .usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT,
    };
    VkMemoryRequirements req;
    if (!create_pass(format) ||
        !checked(vkCreateImage(g.device, &image, NULL, &g.color_image), "create offscreen color image")) return false;
    vkGetImageMemoryRequirements(g.device, g.color_image, &req);
    if (!allocate_target_memory(req, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &g.color_memory) ||
        !checked(vkBindImageMemory(g.device, g.color_image, g.color_memory, 0), "bind offscreen color memory") ||
        !checked(vkCreateBuffer(g.device, &buffer, NULL, &g.read_buffer), "create readback buffer")) return false;
    vkGetBufferMemoryRequirements(g.device, g.read_buffer, &req);
    if (!allocate_target_memory(req, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &g.read_memory) ||
        !checked(vkBindBufferMemory(g.device, g.read_buffer, g.read_memory, 0), "bind readback memory")) return false;
    void *mapped;
    if (!checked(vkMapMemory(g.device, g.read_memory, 0, bytes, 0, &mapped), "map readback memory")) return false;
    g.read_mapped = mapped;
    g.targets = calloc(1, sizeof *g.targets);
    if (!g.targets) return false;
    g.target_count = 1;
    const VkImageViewCreateInfo view = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO, .image = g.color_image,
        .viewType = VK_IMAGE_VIEW_TYPE_2D, .format = format,
        .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    if (!checked(vkCreateImageView(g.device, &view, NULL, &g.targets[0].view), "create offscreen image view")) return false;
    const VkFramebufferCreateInfo fb = {
        .sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO, .renderPass = g.pass,
        .attachmentCount = 1, .pAttachments = &g.targets[0].view, .width = w, .height = h, .layers = 1,
    };
    return checked(vkCreateFramebuffer(g.device, &fb, NULL, &g.targets[0].framebuffer), "create offscreen framebuffer");
}

int64_t rn_vk_offscreen_open(int64_t width, int64_t height) {
    if (g.open || width <= 0 || width > 2048 || height <= 0 || height > 2048) return 0;
    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Ran Pong", .apiVersion = VK_API_VERSION_1_0,
    };
    const VkInstanceCreateInfo info = {.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app};
    if (!checked(vkCreateInstance(&info, NULL, &g.instance), "create offscreen Vulkan instance") || !select_device()) goto fail;
#ifdef __ANDROID__
    VkPhysicalDeviceProperties gpu;
    vkGetPhysicalDeviceProperties(g.physical, &gpu);
    __android_log_print(ANDROID_LOG_INFO, "RanPong", "Offscreen Vulkan GPU=%s api=%u driver=%u",
                        gpu.deviceName, gpu.apiVersion, gpu.driverVersion);
#endif
    g.logical_width = (uint32_t)width;
    g.logical_height = (uint32_t)height;
    g.extent = (VkExtent2D){g.logical_width, g.logical_height};
    if (!create_device() || !create_offscreen_target()) goto fail;
    g.open = true;
    return 1;
fail:
    rn_vk_window_close();
    return 0;
}

static void copy_offscreen_frame(void) {
    const VkImageMemoryBarrier image = {
        .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, .dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT,
        .oldLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, .newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .image = g.color_image, .subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1},
    };
    vkCmdPipelineBarrier(g.cmd, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, NULL, 0, NULL, 1, &image);
    const VkBufferImageCopy copy = {
        .imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1},
        .imageExtent = {g.extent.width, g.extent.height, 1},
    };
    vkCmdCopyImageToBuffer(g.cmd, g.color_image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, g.read_buffer, 1, &copy);
    const VkBufferMemoryBarrier host = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT, .dstAccessMask = VK_ACCESS_HOST_READ_BIT,
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer = g.read_buffer, .size = VK_WHOLE_SIZE,
    };
    vkCmdPipelineBarrier(g.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_HOST_BIT,
                         0, 0, NULL, 1, &host, 0, NULL);
}
#endif

static bool valid_size(int64_t width, int64_t height) {
    return width > 0 && width <= max_window_size && height > 0 && height <= max_window_size;
}

int64_t rn_vk_window_open(const char *title, int64_t width, int64_t height, int64_t logical_width, int64_t logical_height) {
    if (g.open || !valid_size(width, height) || !valid_size(logical_width, logical_height)) return 0;
    if (!rn_vk_platform_open((int)width, (int)height, title)) goto fail;
    uint32_t extension_count = 0;
    const char *const *extensions = rn_vk_platform_extensions(&extension_count);
    if (!extensions || !extension_count) goto fail;
    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = title, .apiVersion = VK_API_VERSION_1_0,
    };
    const VkInstanceCreateInfo instance = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app,
        .enabledExtensionCount = extension_count, .ppEnabledExtensionNames = extensions,
    };
    if (!checked(vkCreateInstance(&instance, NULL, &g.instance), "create instance") ||
        !checked(rn_vk_platform_surface(g.instance, &g.surface), "create surface")) goto fail;
    if (!select_device()) {
        fputs("Vulkan window: no device with a combined graphics/present queue and swapchain support\n", stderr);
        goto fail;
    }
#ifdef __ANDROID__
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(g.physical, &properties);
    __android_log_print(ANDROID_LOG_INFO, "RanPong", "Vulkan GPU=%s api=%u driver=%u",
                        properties.deviceName, properties.apiVersion, properties.driverVersion);
#endif
    if (!create_device()) goto fail;
#ifdef RN_VK_TEST_SPRITES
    if (!vk_sprite_probe_init(&g.probe, g.device, g.physical)) goto fail;
#endif
    g.logical_width = (uint32_t)logical_width;
    g.logical_height = (uint32_t)logical_height;
    if (refresh_swapchain() == present_error) goto fail;
    g.open = true;
    return 1;
fail:
    rn_vk_window_close();
    return 0;
}

int64_t rn_vk_window_poll(void) { return g.open && !g.failed && rn_vk_platform_poll(); }
int64_t rn_vk_window_key(int64_t key) { return g.open && rn_vk_platform_key(key); }
int64_t rn_vk_window_generation(void) { return g.generation; }

int64_t rn_vk_window_resize(int64_t width, int64_t height) {
    if (!g.open || !valid_size(width, height)) return 0;
    rn_vk_platform_resize((int)width, (int)height);
    return 1;
}

int64_t rn_vk_window_enable_sprites(const char *vert, const char *frag) {
    if (!g.open || g.failed || g.recording || g.sprites.layout) return 0;
    if (!vk_sprites_init(&g.sprites, g.device, g.physical, g.queue, g.family, max_draws, vert, frag) ||
        (g.pass && !vk_sprites_rebuild_pipeline(&g.sprites, g.pass))) {
        vk_sprites_destroy(&g.sprites);
        return 0;
    }
    return 1;
}

int64_t rn_vk_window_texture(const char *path) {
    if (!g.open || g.failed || g.recording) return 0;
    return vk_sprites_load_texture(&g.sprites, path);
}

int64_t rn_vk_window_drop_texture(int64_t id) {
    return g.open && !g.failed && !g.recording && vk_sprites_release(&g.sprites, id);
}

static bool queue_sprite(const vk_sprite_texture *texture, int64_t x, int64_t y, int64_t width, int64_t height,
                         uint32_t left, uint32_t top, uint32_t source_width, uint32_t source_height, uint32_t rgba) {
    if (!g.recording || !valid_size(width, height)) return false;
    if (x >= g.logical_width || y >= g.logical_height || x <= -width || y <= -height) return true;
    if (g.count == max_draws) return false;
    /* Only intersecting rectangles reach these sums. Keep the original
     * bounds so raster clipping does not squeeze the visible UV region. */
    g.draws[g.count++] = (draw){.texture = texture->set, .data.sprite = {
        .destination = {(float)x / g.logical_width, (float)y / g.logical_height,
                        (float)(x + width) / g.logical_width, (float)(y + height) / g.logical_height},
        .source = {(int32_t)left, (int32_t)top, (int32_t)(left + source_width), (int32_t)(top + source_height)},
        .tint = {(uint8_t)(rgba >> 24), (uint8_t)(rgba >> 16), (uint8_t)(rgba >> 8), (uint8_t)rgba},
    }};
    return true;
}

int64_t rn_vk_window_sprite_tinted(int64_t id, int64_t x, int64_t y, int64_t extent, int64_t region, int64_t rgba) {
    const vk_sprite_texture *texture = vk_sprites_lookup(&g.sprites, id);
    const uint64_t packed = (uint64_t)region, size = (uint64_t)extent;
    if (!texture || packed >> 48 || size >> 28 || rgba < 0 || rgba > UINT32_MAX) return 0;
    const int64_t width = size & 0x3fff, height = size >> 14;
    if (!packed) return queue_sprite(texture, x, y, width, height, 0, 0, texture->width, texture->height, (uint32_t)rgba);
    /* Four unsigned 12-bit fields, low to high: x, y, width, height.
     * This is private to the narrow six-argument Ran FFI. */
    const uint32_t left = packed & 0xfff, top = (packed >> 12) & 0xfff;
    const uint32_t source_width = (packed >> 24) & 0xfff, source_height = (packed >> 36) & 0xfff;
    if (!source_width || !source_height || left >= texture->width || top >= texture->height ||
        source_width > texture->width - left || source_height > texture->height - top) return 0;
    return queue_sprite(texture, x, y, width, height, left, top, source_width, source_height, (uint32_t)rgba);
}

int64_t rn_vk_window_begin(int64_t rgb) {
    if (!g.open || g.failed || g.recording || rgb < 0 || rgb > 0xffffff) return 0;
    g.background = (uint32_t)rgb;
    g.count = 0;
    g.recording = true;
    return 1;
}

int64_t rn_vk_window_rect(int64_t x, int64_t y, int64_t width, int64_t height, int64_t rgb) {
    if (!g.recording || width <= 0 || height <= 0 || rgb < 0 || rgb > 0xffffff) return 0;
    if (x >= g.logical_width || y >= g.logical_height || x <= -width || y <= -height) return 1;
    if (x < 0) { width += x; x = 0; }
    if (y < 0) { height += y; y = 0; }
    if (width > g.logical_width - x) width = g.logical_width - x;
    if (height > g.logical_height - y) height = g.logical_height - y;
    if (g.count == max_draws) return 0;
    g.draws[g.count++] = (draw){.data.rect = {(uint32_t)x, (uint32_t)y, (uint32_t)(x + width),
                                               (uint32_t)(y + height), (uint32_t)rgb}};
    return 1;
}

static VkClearColorValue color(uint32_t rgb) {
    return (VkClearColorValue){.float32 = {
        ((rgb >> 16) & 255u) / 255.0f, ((rgb >> 8) & 255u) / 255.0f, (rgb & 255u) / 255.0f, 1.0f,
    }};
}

/* Fit the logical canvas in the framebuffer while preserving its aspect ratio. */
static VkRect2D canvas_area(void) {
    VkExtent2D fit = g.extent;
    if ((uint64_t)fit.width * g.logical_height > (uint64_t)fit.height * g.logical_width) {
        fit.width = (uint64_t)fit.height * g.logical_width / g.logical_height;
    } else {
        fit.height = (uint64_t)fit.width * g.logical_height / g.logical_width;
    }
    if (!fit.width) fit.width = 1;
    if (!fit.height) fit.height = 1;
    return (VkRect2D){{(int32_t)((g.extent.width - fit.width) / 2),
                       (int32_t)((g.extent.height - fit.height) / 2)}, fit};
}

static void paint(VkRect2D area, uint32_t rgb) {
    const VkClearAttachment paint_color = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .clearValue.color = color(rgb)};
    const VkClearRect rect = {.rect = area, .layerCount = 1};
    vkCmdClearAttachments(g.cmd, 1, &paint_color, 1, &rect);
}

static bool record_frame(uint32_t index) {
    const VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO, .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    if (!checked(vkResetCommandPool(g.device, g.pool, 0), "reset command pool") ||
        !checked(vkBeginCommandBuffer(g.cmd, &begin), "begin frame commands")) return false;
    const VkClearValue bars = {.color = color(0)};
    const VkRenderPassBeginInfo pass = {
        .sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO, .renderPass = g.pass,
        .framebuffer = g.targets[index].framebuffer, .renderArea = {{0, 0}, g.extent},
        .clearValueCount = 1, .pClearValues = &bars,
    };
    vkCmdBeginRenderPass(g.cmd, &pass, VK_SUBPASS_CONTENTS_INLINE);
    const VkRect2D canvas = canvas_area();
    paint(canvas, g.background);
    bool sprites_bound = false;
#ifdef RN_VK_TEST_SPRITES
    uint32_t sprites = 0, batches = 0;
#endif
    for (uint32_t i = 0; i < g.count;) {
        const draw *item = &g.draws[i];
        if (item->texture) {
            if (!sprites_bound) {
                vk_sprites_bind(&g.sprites, g.cmd, canvas);
                sprites_bound = true;
            }
            /* Never sort: a different texture or a rectangle ends the run.
             * The prior frame fence has completed; coherent writes made
             * here become visible to the GPU when this frame is submitted. */
            const uint32_t first = i;
            do {
                g.sprites.instances[i] = g.draws[i].data.sprite;
                ++i;
            } while (i < g.count && g.draws[i].texture == item->texture);
            vk_sprites_draw_batch(&g.sprites, g.cmd, item->texture, first, i - first);
#ifdef RN_VK_TEST_SPRITES
            sprites += i - first;
            ++batches;
#endif
            continue;
        }
        ++i;
        const rectangle r = item->data.rect;
        const uint32_t x = (uint64_t)r.x * canvas.extent.width / g.logical_width;
        const uint32_t y = (uint64_t)r.y * canvas.extent.height / g.logical_height;
        const uint32_t end_x = (uint64_t)r.end_x * canvas.extent.width / g.logical_width;
        const uint32_t end_y = (uint64_t)r.end_y * canvas.extent.height / g.logical_height;
        if (x == end_x || y == end_y) continue;
        const VkOffset2D start = {canvas.offset.x + (int32_t)x, canvas.offset.y + (int32_t)y};
        paint((VkRect2D){start, {end_x - x, end_y - y}}, r.rgb);
    }
    vkCmdEndRenderPass(g.cmd);
#ifdef RN_VK_OFFSCREEN
    if (!g.surface) copy_offscreen_frame();
#endif
#ifdef RN_VK_TEST_SPRITES
    if (!vk_sprite_probe_batches(sprites, batches)) return false;
    vk_sprite_probe_copy(&g.probe, g.cmd, g.targets[index].image, canvas, g.logical_width, g.logical_height);
#endif
    return checked(vkEndCommandBuffer(g.cmd), "end frame commands");
}

static int present_frame(void) {
    const int ready = refresh_swapchain();
    if (ready != present_ok) return ready;
    if (!checked(vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, UINT64_MAX), "wait for frame")) return present_error;
    uint32_t index;
    const VkResult acq = vkAcquireNextImageKHR(g.device, g.swap, UINT64_C(100000000), g.available, VK_NULL_HANDLE, &index);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) { g.outdated = true; return present_skipped; }
    if (acq == VK_TIMEOUT || acq == VK_NOT_READY) return present_skipped;
    if (acq == VK_SUBOPTIMAL_KHR) g.outdated = true;
    else if (!checked(acq, "acquire next image")) return present_error;

    if (!record_frame(index) || !checked(vkResetFences(g.device, 1, &g.fence), "reset frame fence")) return present_error;
    const VkSemaphore finished = g.targets[index].ready;
    const VkPipelineStageFlags stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .waitSemaphoreCount = 1, .pWaitSemaphores = &g.available,
        .pWaitDstStageMask = &stage, .commandBufferCount = 1, .pCommandBuffers = &g.cmd,
        .signalSemaphoreCount = 1, .pSignalSemaphores = &finished,
    };
    if (!checked(vkQueueSubmit(g.queue, 1, &submit, g.fence), "submit frame")) return present_error;
    const VkPresentInfoKHR present = {
        .sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR, .waitSemaphoreCount = 1, .pWaitSemaphores = &finished,
        .swapchainCount = 1, .pSwapchains = &g.swap, .pImageIndices = &index,
    };
    const VkResult result = vkQueuePresentKHR(g.queue, &present);
#ifdef RN_VK_TEST_SPRITES
    if (!checked(vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, UINT64_MAX), "wait for pixel checks") ||
        !vk_sprite_probe_check(&g.probe, g.device, g.probe_format)) return present_error;
#endif
    if (result == VK_ERROR_OUT_OF_DATE_KHR) { g.outdated = true; return present_skipped; }
    if (result == VK_SUBOPTIMAL_KHR) { g.outdated = true; return present_ok; }
    return checked(result, "present frame") ? present_ok : present_error;
}

int64_t rn_vk_window_present(void) {
    if (!g.recording || !g.surface) return present_error;
    g.recording = false;
    const int result = present_frame();
    if (result == present_error) g.failed = true;
    return result;
}

#ifdef RN_VK_OFFSCREEN
int64_t rn_vk_offscreen_read(void *pixels, size_t row_stride) {
    const size_t row_bytes = (size_t)g.extent.width * 4;
    if (!g.recording || !g.read_mapped || !pixels || row_stride < row_bytes ||
        row_stride > SIZE_MAX / g.extent.height) return present_error;
    g.recording = false;
    const VkSubmitInfo submit = {.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &g.cmd};
    if (!record_frame(0) || !checked(vkResetFences(g.device, 1, &g.fence), "reset offscreen fence") ||
        !checked(vkQueueSubmit(g.queue, 1, &submit, g.fence), "submit offscreen frame") ||
        !checked(vkWaitForFences(g.device, 1, &g.fence, VK_TRUE, UINT64_C(2000000000)), "wait for offscreen frame")) {
        g.failed = true;
        return present_error;
    }
    for (size_t y = 0; y < g.extent.height; ++y)
        memcpy((uint8_t *)pixels + y * row_stride, g.read_mapped + y * row_bytes, row_bytes);
    return present_ok;
}
#endif
