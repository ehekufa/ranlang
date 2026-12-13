/* Headless Vulkan draw: cache two scenes, return to A without upload. */
#include "amber_stage.h"
#include "measure.h"
#include "render.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>


typedef struct {
    VkBuffer buffer;
    VkDeviceMemory memory;
    VkDeviceSize allocation;
} buffer;

typedef struct {
    buffer geometry;
    mesh_texture texture;
} scene_resource;

typedef struct {
    VkDevice device;
    VkQueue queue;
    VkPhysicalDeviceMemoryProperties memory;
    VkCommandPool pool;
    VkCommandBuffer command;
    buffer staging;
    mesh_renderer renderer;
    unsigned uploads;
    measurement *sample;
} gpu;

static void drop_buffer(void *context, void *resource) {
    gpu *g = context;
    buffer *b = resource;
    if (b->buffer) vkDestroyBuffer(g->device, b->buffer, NULL);
    if (b->memory) vkFreeMemory(g->device, b->memory, NULL);
    *b = (buffer){0};
}

static bool make_buffer(gpu *g, buffer *b, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags flags) {
    const VkBufferCreateInfo info = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, .size = size,
        .usage = usage, .sharingMode = VK_SHARING_MODE_EXCLUSIVE,
    };
    if (vkCreateBuffer(g->device, &info, NULL, &b->buffer) != VK_SUCCESS) return false;
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(g->device, b->buffer, &req);
    for (uint32_t i = 0; i < g->memory.memoryTypeCount; ++i) {
        if (!(req.memoryTypeBits & (UINT32_C(1) << i))) continue;
        if ((g->memory.memoryTypes[i].propertyFlags & flags) != flags) continue;
        const VkMemoryAllocateInfo alloc = {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, .allocationSize = req.size,
            .memoryTypeIndex = i,
        };
        b->allocation = req.size;
        return vkAllocateMemory(g->device, &alloc, NULL, &b->memory) == VK_SUCCESS &&
               vkBindBufferMemory(g->device, b->buffer, b->memory, 0) == VK_SUCCESS;
    }
    return false;
}

static bool begin_commands(gpu *g) {
    if (vkResetCommandPool(g->device, g->pool, 0) != VK_SUCCESS) return false;
    const VkCommandBufferBeginInfo begin = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
        .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT,
    };
    return vkBeginCommandBuffer(g->command, &begin) == VK_SUCCESS;
}

static bool submit_recorded_commands(gpu *g) {
    const VkSubmitInfo submit = {
        .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &g->command,
    };
    return vkQueueSubmit(g->queue, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
           vkQueueWaitIdle(g->queue) == VK_SUCCESS;
}

static const uint8_t white_texel[] = {255, 255, 255, 255};

static size_t scene_upload_size(const rn_stage_scene *scene) {
    return scene->vertex_bytes + scene->index_bytes + (scene->texture ? scene->texture_bytes : sizeof white_texel);
}

static bool upload(gpu *g, scene_resource *resource, const rn_stage_scene *scene, uint64_t started) {
    buffer *b = &resource->geometry;
    const VkExtent3D extent = {scene->texture ? scene->texture_width : 1,
                              scene->texture ? scene->texture_height : 1, 1};
    const size_t bytes = scene->vertex_bytes + scene->index_bytes;
    VkBufferUsageFlags usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT | VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    if (scene->indices) usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
    if (!make_buffer(g, b, bytes, usage, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) return false;
    if (!mesh_texture_create(&resource->texture, &g->renderer, g->device, &g->memory, extent)) return false;
    const size_t staging_size = scene_upload_size(scene);
    void *mapped;
    if (vkMapMemory(g->device, g->staging.memory, 0, staging_size, 0, &mapped) != VK_SUCCESS) return false;
    memcpy(mapped, scene->vertices, scene->vertex_bytes);
    if (scene->indices) {
        uint8_t *destination = (uint8_t *)mapped + scene->vertex_bytes;
        const uint32_t one = 1;
        if (*(const uint8_t *)&one) memcpy(destination, scene->indices, scene->index_bytes);
        else {
            for (size_t i = 0; i < scene->index_bytes; i += RN_STAGE_INDEX_STRIDE) {
                const uint8_t *index = scene->indices + i;
                const uint32_t value = index[0] | ((uint32_t)index[1] << 8) |
                                       ((uint32_t)index[2] << 16) | ((uint32_t)index[3] << 24);
                memcpy(destination + i, &value, sizeof value);
            }
        }
    }
    memcpy((uint8_t *)mapped + bytes, scene->texture ? scene->texture : white_texel, staging_size - bytes);
    vkUnmapMemory(g->device, g->staging.memory);
    if (!begin_commands(g)) return false;
    const VkBufferCopy copy = { .size = bytes };
    vkCmdCopyBuffer(g->command, g->staging.buffer, b->buffer, 1, &copy);
    const VkBufferMemoryBarrier vertex = {
        .sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER,
        .srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT,
        .dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | (scene->indices ? VK_ACCESS_INDEX_READ_BIT : 0),
        .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED, .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
        .buffer = b->buffer, .size = VK_WHOLE_SIZE,
    };
    vkCmdPipelineBarrier(g->command, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                        0, 0, NULL, 1, &vertex, 0, NULL);
    mesh_texture_copy(&resource->texture, g->command, g->staging.buffer, bytes, extent);
    if (vkEndCommandBuffer(g->command) != VK_SUCCESS) return false;
    const uint64_t recorded = measure_record(g->sample, g->uploads ? prep_b : prep_a, started);
    if (!submit_recorded_commands(g)) return false;
    measure_record(g->sample, g->uploads ? queue_b : queue_a, recorded);
    ++g->uploads;
    return true;
}

static bool render_frame(gpu *g, const scene_resource *mesh, const rn_stage_scene *scene, uint8_t *image, metric kind) {
    const uint64_t started = measure_tick(kind == metric_count ? NULL : g->sample);
    if (!begin_commands(g)) return false;
    mesh_renderer_draw(&g->renderer, g->command, mesh->geometry.buffer, mesh->texture.set, g->staging.buffer, scene);
    if (vkEndCommandBuffer(g->command) != VK_SUCCESS || !submit_recorded_commands(g)) return false;
    void *mapped;
    if (vkMapMemory(g->device, g->staging.memory, 0, frame_bytes, 0, &mapped) != VK_SUCCESS) return false;
    memcpy(image, mapped, frame_bytes);
    vkUnmapMemory(g->device, g->staging.memory);
    if (kind != metric_count) measure_record(g->sample, kind, started);
    return true;
}

static bool pixel_is(const uint8_t *frame, size_t x, size_t y, uint8_t red, uint8_t green, uint8_t blue) {
    const uint8_t *pixel = frame + (y * side + x) * 4;
    return pixel[0] == red && pixel[1] == green && pixel[2] == blue && pixel[3] == 255;
}

static void release_scene(void *context, void *resource) {
    gpu *g = context;
    scene_resource *mesh = resource;
    mesh_texture_drop(&mesh->texture, g->device);
    drop_buffer(g, &mesh->geometry);
    free(resource);
}

static void *prepare_scene(void *context, uint32_t id, const rn_stage_scene *scene, size_t *bytes) {
    (void)id;
    gpu *g = context;
    const uint64_t started = measure_tick(g->sample);
    scene_resource *mesh = calloc(1, sizeof(*mesh));
    if (!mesh) return NULL;
    if (!upload(g, mesh, scene, started) || mesh->geometry.allocation > SIZE_MAX ||
        mesh->texture.allocation > SIZE_MAX - mesh->geometry.allocation) {
        release_scene(context, mesh);
        return NULL;
    }
    *bytes = (size_t)(mesh->geometry.allocation + mesh->texture.allocation);
    return mesh;
}

static bool matches_collision(const rn_stage_scene *scene, bool left_scene) {
    if (!scene->collider_count) return true; /* v1/v2 geometry-only image. */
    const rn_stage_aabb left = {-120, 0, -100, 10};
    const rn_stage_aabb right = {100, 0, 120, 10};
    const rn_stage_aabb touching = {-80, -20, -70, 0};
    uint32_t hit = UINT32_MAX;
    if (rn_stage_scene_overlap(scene, left_scene ? right : left, NULL) ||
        rn_stage_scene_overlap(scene, touching, NULL) ||
        !rn_stage_scene_overlap(scene, left_scene ? left : right, &hit) || hit != 0) return false;
    if (!left_scene) return true;
    const rn_stage_aabb second = {-65, 17, -50, 25};
    return rn_stage_scene_overlap(scene, second, &hit) && hit == 1;
}

static bool activate_resident(gpu *g, rn_stage *stage, uint32_t id, metric kind) {
    const uint64_t started = measure_tick(g->sample);
    const rn_stage_result result = rn_stage_activate(stage, id);
    measure_record(g->sample, kind, started);
    return result == RN_STAGE_RESIDENT;
}

static int scene_check(gpu *g, const rn_stage_image *image, bool announce) {
    g->uploads = 0;
    rn_stage stage;
    rn_stage_slot slots[2];
    uint8_t first_frame[frame_bytes], frame[frame_bytes];
    if (!rn_stage_init(&stage, image, slots, 2, 1024 * 1024, prepare_scene, release_scene, g)) return 1;
    int result = 1;
    if (rn_stage_activate(&stage, 1) != RN_STAGE_PREPARED) goto cleanup;
    const rn_stage_active *current = rn_stage_current(&stage);
    const scene_resource *first = current->resource;
    const VkBuffer original = first->geometry.buffer;
    const bool indexed = current->scene.indices != NULL;
    const bool textured = image->version >= 4;
    const VkImage original_texture = first->texture.image;
    if (g->uploads != 1 || !matches_collision(&current->scene, true) ||
        !render_frame(g, current->resource, &current->scene, first_frame, frame_first_a) ||
        !pixel_is(first_frame, 16, 32, 255, 0, 0) || !pixel_is(first_frame, textured ? 30 : 32, 48, 0, 0, 255) ||
        !pixel_is(first_frame, 48, 32, 0, 0, 0) ||
        (textured && !pixel_is(first_frame, 36, 48, 255, 255, 0)) ||
        (indexed && !pixel_is(first_frame, 36, 56, 0, textured ? 255 : 0, 255))) goto cleanup;
    if (rn_stage_preload(&stage, 2) != RN_STAGE_PREPARED || g->uploads != 2) goto cleanup;
    current = rn_stage_current(&stage);
    if (current->id != 1 || current->resource != first || !matches_collision(&current->scene, true) ||
        !render_frame(g, current->resource, &current->scene, frame, metric_count) ||
        memcmp(first_frame, frame, frame_bytes) != 0) goto cleanup;
    if (!activate_resident(g, &stage, 2, activate_b)) goto cleanup;
    current = rn_stage_current(&stage);
    if (current->resource == first || g->uploads != 2 || !matches_collision(&current->scene, false) ||
        !render_frame(g, current->resource, &current->scene, frame, frame_b) ||
        !pixel_is(frame, 16, 32, 0, 0, 0) || !pixel_is(frame, 32, 48, 0, 0, 0) ||
        !pixel_is(frame, 48, 32, 0, textured ? 128 : 255, 0)) goto cleanup;
    if (!activate_resident(g, &stage, 1, activate_a)) goto cleanup;
    current = rn_stage_current(&stage);
    if (current->resource != first || first->geometry.buffer != original ||
        first->texture.image != original_texture || g->uploads != 2 ||
        !matches_collision(&current->scene, true) || !render_frame(g, current->resource, &current->scene, frame, frame_return_a) ||
        memcmp(first_frame, frame, frame_bytes) != 0) goto cleanup;
    if (announce) {
        printf("Amber Stage Vulkan: drew A (2 meshes) -> B (1 mesh) -> A, %s, B preloaded, 2 uploads, pixels verified\n",
               indexed ? "indexed" : "non-indexed");
        if (textured) puts("Amber Stage Vulkan: per-scene atlas sampling and reuse verified");
        if (image->version >= 3) puts("Amber Stage CPU: scene-local AABB collisions verified");
    }
    result = 0;
cleanup:
    rn_stage_clear(&stage);
    return result;
}

static VkPhysicalDevice pick_device(VkInstance instance, uint32_t *family) {
    uint32_t count = 0;
    if (vkEnumeratePhysicalDevices(instance, &count, NULL) != VK_SUCCESS || !count) return VK_NULL_HANDLE;
    VkPhysicalDevice *list = calloc(count, sizeof(*list));
    if (!list) return VK_NULL_HANDLE;
    VkPhysicalDevice device = VK_NULL_HANDLE;
    if (vkEnumeratePhysicalDevices(instance, &count, list) == VK_SUCCESS) {
        for (uint32_t i = 0; i < count && !device; ++i) {
            uint32_t families = 0;
            vkGetPhysicalDeviceQueueFamilyProperties(list[i], &families, NULL);
            if (!families) continue;
            VkQueueFamilyProperties *props = calloc(families, sizeof(*props));
            if (!props) break;
            vkGetPhysicalDeviceQueueFamilyProperties(list[i], &families, props);
            for (uint32_t j = 0; j < families; ++j) {
                if (props[j].queueCount && (props[j].queueFlags & VK_QUEUE_GRAPHICS_BIT)) {
                    device = list[i];
                    *family = j;
                    break;
                }
            }
            free(props);
        }
    }
    free(list);
    return device;
}

static uint8_t *load_scene_bytes(const char *path, size_t *size) {
    FILE *input = fopen(path, "rb");
    if (!input) { perror(path); return NULL; }
    uint8_t *bytes = NULL;
    long count;
    if (!fseek(input, 0, SEEK_END) && (count = ftell(input)) > 0 &&
        count <= RN_STAGE_IMAGE_LIMIT && !fseek(input, 0, SEEK_SET)) {
        bytes = malloc((size_t)count);
        if (bytes && (fread(bytes, 1, (size_t)count, input) != (size_t)count ||
                      fgetc(input) != EOF || ferror(input))) {
            free(bytes);
            bytes = NULL;
        }
        if (bytes) *size = (size_t)count;
    }
    if (fclose(input) != 0) { free(bytes); return NULL; }
    return bytes;
}

static unsigned measurement_count(const char *arg) {
    unsigned count = 0;
    for (; *arg; ++arg) {
        if (*arg < '0' || *arg > '9') return 0;
        count = count * 10 + (unsigned)(*arg - '0');
        if (count > max_measurements) return 0;
    }
    return count;
}

static int run_checks(gpu *g, VkPhysicalDevice physical, const rn_stage_image *image, size_t size,
                      const rn_stage_scene *a, const rn_stage_scene *b, unsigned count) {
    /* The regular checked run is also an excluded warm-up in timing mode. */
    if (scene_check(g, image, true)) return 1;
    if (!count) return 0;
    measurement *samples = calloc(count, sizeof *samples);
    if (!samples) { fputs("Could not allocate timing samples\n", stderr); return 1; }
    int result = 0;
    for (unsigned i = 0; i < count; ++i) {
        g->sample = &samples[i];
        if (scene_check(g, image, false) || g->sample->clock_failed) {
            if (g->sample->clock_failed) fputs("Monotonic timing clock unavailable\n", stderr);
            result = 1;
            break;
        }
    }
    g->sample = NULL;
    if (!result) {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physical, &properties);
        printf("Vulkan device: %s (vendor 0x%04" PRIx32 ", device 0x%04" PRIx32 ", driver raw 0x%08" PRIx32 ")\n",
               properties.deviceName, properties.vendorID, properties.deviceID, properties.driverVersion);
        printf("Workload: RNAS v%" PRIu32 ", %zu input bytes, %dx%d target, upload A=%zu B=%zu bytes\n",
               image->version, size, side, side, scene_upload_size(a), scene_upload_size(b));
        measure_report(samples, count);
    }
    free(samples);
    return result;
}

int main(int argc, char **argv) {
    unsigned count = 0;
    if (argc != 4 && (argc != 6 || strcmp(argv[4], "--measure") || !(count = measurement_count(argv[5])))) {
        fprintf(stderr, "Usage: amber-stage-vulkan scene.bin mesh.vert.spv mesh.frag.spv [--measure 1-%d]\n", max_measurements);
        return 2;
    }
    size_t size;
    uint8_t *bytes = load_scene_bytes(argv[1], &size);
    if (!bytes) { fputs("Could not read baked scene image\n", stderr); return 1; }
    rn_stage_image image;
    rn_stage_scene a, b;
    const rn_stage_image_status status = rn_stage_image_open(&image, bytes, size);
    if (status != RN_STAGE_IMAGE_OK || !rn_stage_image_find(&image, 1, &a) || !rn_stage_image_find(&image, 2, &b) ||
        a.mesh_count != 2 || b.mesh_count != 1 ||
        (image.version >= 3 && (a.collider_count != 2 || b.collider_count != 1)) ||
        (image.version >= 4 && (!a.texture || !b.texture))) {
        fputs(status == RN_STAGE_IMAGE_UNSUPPORTED_VERSION ? "Unsupported scene image version\n" : "Invalid demo scene image\n", stderr);
        free(bytes);
        return 1;
    }
    size_t stage_size = frame_bytes;
    if (scene_upload_size(&a) > stage_size) stage_size = scene_upload_size(&a);
    if (scene_upload_size(&b) > stage_size) stage_size = scene_upload_size(&b);
    const VkApplicationInfo app = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO, .pApplicationName = "Ran Amber Stage cache",
        .apiVersion = VK_API_VERSION_1_0,
    };
    const VkInstanceCreateInfo info = { .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO, .pApplicationInfo = &app };
    VkInstance instance;
    const VkResult created = vkCreateInstance(&info, NULL, &instance);
    if (created != VK_SUCCESS) {
        fprintf(stderr, "Could not initialize Vulkan (%d)\n", (int)created);
        free(bytes);
        return created == VK_ERROR_INCOMPATIBLE_DRIVER ? 77 : 1;
    }
    gpu g = {0};
    int result = 1;
    uint32_t family;
    const VkPhysicalDevice physical = pick_device(instance, &family);
    if (!physical) { result = 77; goto cleanup; }
    vkGetPhysicalDeviceMemoryProperties(physical, &g.memory);
    const float priority = 1.0f;
    const VkDeviceQueueCreateInfo queue = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO, .queueFamilyIndex = family,
        .queueCount = 1, .pQueuePriorities = &priority,
    };
    const VkDeviceCreateInfo device = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, .queueCreateInfoCount = 1, .pQueueCreateInfos = &queue,
    };
    if (vkCreateDevice(physical, &device, NULL, &g.device) != VK_SUCCESS) goto cleanup;
    vkGetDeviceQueue(g.device, family, 0, &g.queue);
    const VkCommandPoolCreateInfo pool = { .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO, .queueFamilyIndex = family };
    if (vkCreateCommandPool(g.device, &pool, NULL, &g.pool) != VK_SUCCESS) goto cleanup;
    const VkCommandBufferAllocateInfo cmd = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO, .commandPool = g.pool,
        .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY, .commandBufferCount = 1,
    };
    if (vkAllocateCommandBuffers(g.device, &cmd, &g.command) != VK_SUCCESS) goto cleanup;
    if (!make_buffer(&g, &g.staging, stage_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) goto cleanup;
    if (!mesh_renderer_init(&g.renderer, g.device, physical, argv[2], argv[3])) goto cleanup;
    result = run_checks(&g, physical, &image, size, &a, &b, count);
cleanup:
    if (g.device) {
        mesh_renderer_drop(&g.renderer, g.device);
        drop_buffer(&g, &g.staging);
        if (g.pool) vkDestroyCommandPool(g.device, g.pool, NULL);
        vkDestroyDevice(g.device, NULL);
    }
    vkDestroyInstance(instance, NULL);
    free(bytes);
    if (result == 77) fputs("No compatible Vulkan device\n", stderr);
    else if (result) fputs("Amber Stage Vulkan residency check failed\n", stderr);
    return result;
}
