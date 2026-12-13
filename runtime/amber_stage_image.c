#include "amber_stage_image.h"

#include <string.h>

enum { v1_header = 32, v2_header = 36, v3_header = 40, v4_header = 44,
       v1_scene = 16, v3_scene = 24, v4_scene = 36,
       v1_mesh = 8, v2_mesh = 16,
       max_scenes = 64, max_meshes = 4096 };

static uint32_t little_u32(const uint8_t *p) {
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t little_i32(const uint8_t *p) {
    const uint32_t word = little_u32(p);
    return word <= INT32_MAX ? (int32_t)word : (int32_t)((int64_t)word - INT64_C(4294967296));
}

static rn_stage_aabb read_aabb(const uint8_t *p) {
    return (rn_stage_aabb){little_i32(p), little_i32(p + 4), little_i32(p + 8), little_i32(p + 12)};
}

static bool nonempty(rn_stage_aabb box) {
    return box.min_x < box.max_x && box.min_y < box.max_y;
}

rn_stage_image_status rn_stage_image_open(rn_stage_image *out, const uint8_t *bytes, size_t size) {
    if (!out || !bytes || size < 8 || size > RN_STAGE_IMAGE_LIMIT || memcmp(bytes, "RNAS", 4) != 0) {
        return RN_STAGE_IMAGE_INVALID;
    }
    const uint32_t version = little_u32(bytes + 4);
    if (version < 1 || version > 4) return RN_STAGE_IMAGE_UNSUPPORTED_VERSION;
    static const uint32_t headers[] = {v1_header, v2_header, v3_header, v4_header};
    const uint32_t header = headers[version - 1];
    const uint32_t scene_stride = version == 4 ? v4_scene : (version == 3 ? v3_scene : v1_scene);
    const uint32_t stride = version >= 2 ? v2_mesh : v1_mesh;
    if (size < header) return RN_STAGE_IMAGE_INVALID;
    const uint32_t scenes = little_u32(bytes + 12);
    const uint32_t meshes = little_u32(bytes + 16);
    if (!scenes || scenes > max_scenes || !meshes || meshes > max_meshes) return RN_STAGE_IMAGE_INVALID;
    const uint32_t mesh_table = header + scenes * scene_stride;
    const uint32_t payload = mesh_table + meshes * stride;
    const size_t index_start = version >= 2 ? little_u32(bytes + 32) : size;
    const size_t collision_start = version >= 3 ? little_u32(bytes + 36) : size;
    const size_t texture_start = version >= 4 ? little_u32(bytes + 40) : size;
    if (payload > index_start || index_start > collision_start || collision_start > texture_start ||
        texture_start > size || little_u32(bytes + 8) != size ||
        little_u32(bytes + 20) != header || little_u32(bytes + 24) != mesh_table ||
        little_u32(bytes + 28) != payload) return RN_STAGE_IMAGE_INVALID;

    uint32_t previous_id = 0, covered = 0;
    size_t collision_cursor = collision_start, texture_cursor = texture_start;
    for (uint32_t i = 0; i < scenes; ++i) {
        const uint8_t *row = bytes + header + i * scene_stride;
        const uint32_t id = little_u32(row);
        const uint32_t first = little_u32(row + 4);
        const uint32_t count = little_u32(row + 8);
        if ((i && id <= previous_id) || little_u32(row + 12) || first != covered || !count || count > meshes - covered) {
            return RN_STAGE_IMAGE_INVALID;
        }
        if (version >= 3) {
            const uint32_t boxes = little_u32(row + 20);
            if (little_u32(row + 16) != collision_cursor || boxes > (texture_start - collision_cursor) / RN_STAGE_COLLIDER_STRIDE) {
                return RN_STAGE_IMAGE_INVALID;
            }
            for (uint32_t n = 0; n < boxes; ++n) {
                if (!nonempty(read_aabb(bytes + collision_cursor))) return RN_STAGE_IMAGE_INVALID;
                collision_cursor += RN_STAGE_COLLIDER_STRIDE;
            }
        }
        if (version >= 4) {
            const uint32_t width = little_u32(row + 28), height = little_u32(row + 32);
            if (little_u32(row + 24) != texture_cursor || (width == 0) != (height == 0) ||
                width > RN_STAGE_TEXTURE_MAX_SIDE || height > RN_STAGE_TEXTURE_MAX_SIDE) return RN_STAGE_IMAGE_INVALID;
            const size_t length = (size_t)width * height * RN_STAGE_TEXEL_STRIDE;
            if (length > size - texture_cursor) return RN_STAGE_IMAGE_INVALID;
            texture_cursor += length;
        }
        previous_id = id;
        covered += count;
    }
    if (covered != meshes || collision_cursor != texture_start || texture_cursor != size) return RN_STAGE_IMAGE_INVALID;

    size_t vertex_cursor = payload, index_cursor = index_start;
    for (uint32_t i = 0; i < meshes; ++i) {
        const uint8_t *row = bytes + mesh_table + i * stride;
        const uint32_t vertices = little_u32(row + 4);
        if (little_u32(row) != vertex_cursor || vertices < 3 || (version == 1 && vertices % 3) ||
            vertices > (index_start - vertex_cursor) / RN_STAGE_VERTEX_STRIDE) return RN_STAGE_IMAGE_INVALID;
        vertex_cursor += (size_t)vertices * RN_STAGE_VERTEX_STRIDE;
        if (version >= 2) {
            const uint32_t indices = little_u32(row + 12);
            if (little_u32(row + 8) != index_cursor || !indices || indices % 3 ||
                indices > (collision_start - index_cursor) / RN_STAGE_INDEX_STRIDE) return RN_STAGE_IMAGE_INVALID;
            for (uint32_t n = 0; n < indices; ++n) {
                if (little_u32(bytes + index_cursor + n * RN_STAGE_INDEX_STRIDE) >= vertices) return RN_STAGE_IMAGE_INVALID;
            }
            index_cursor += (size_t)indices * RN_STAGE_INDEX_STRIDE;
        }
    }
    if (vertex_cursor != index_start || index_cursor != collision_start) return RN_STAGE_IMAGE_INVALID;
    *out = (rn_stage_image){.bytes = bytes, .version = version, .scene_count = scenes, .scene_table = header, .scene_stride = scene_stride,
                           .mesh_table = mesh_table, .mesh_stride = stride};
    return RN_STAGE_IMAGE_OK;
}

bool rn_stage_image_find(const rn_stage_image *image, uint32_t id, rn_stage_scene *out) {
    for (uint32_t i = 0; i < image->scene_count; ++i) {
        const uint8_t *row = image->bytes + image->scene_table + i * image->scene_stride;
        if (little_u32(row) != id) continue;
        const uint32_t first = little_u32(row + 4);
        const uint32_t count = little_u32(row + 8);
        const uint8_t *meshes = image->bytes + image->mesh_table + first * image->mesh_stride;
        const uint8_t *last = meshes + (count - 1) * image->mesh_stride;
        const uint32_t begin = little_u32(meshes);
        const uint32_t end = little_u32(last) + little_u32(last + 4) * RN_STAGE_VERTEX_STRIDE;
        *out = (rn_stage_scene){.vertices = image->bytes + begin, .vertex_bytes = end - begin,
                               .mesh_rows = meshes, .mesh_count = count, .mesh_stride = image->mesh_stride};
        if (image->mesh_stride == v2_mesh) {
            const uint32_t index_begin = little_u32(meshes + 8);
            const uint32_t index_end = little_u32(last + 8) + little_u32(last + 12) * RN_STAGE_INDEX_STRIDE;
            out->indices = image->bytes + index_begin;
            out->index_bytes = index_end - index_begin;
        }
        if (image->version >= 3) {
            out->collider_count = little_u32(row + 20);
            if (out->collider_count) out->colliders = image->bytes + little_u32(row + 16);
        }
        if (image->version >= 4) {
            out->texture_width = little_u32(row + 28);
            out->texture_height = little_u32(row + 32);
            if (out->texture_width) {
                out->texture = image->bytes + little_u32(row + 24);
                out->texture_bytes = (size_t)out->texture_width * out->texture_height * RN_STAGE_TEXEL_STRIDE;
            }
        }
        return true;
    }
    return false;
}

bool rn_stage_scene_draw_range(const rn_stage_scene *scene, uint32_t mesh,
                               uint32_t *first_vertex, uint32_t *vertex_count) {
    if (mesh >= scene->mesh_count) return false;
    const uint8_t *row = scene->mesh_rows + mesh * scene->mesh_stride;
    *first_vertex = (little_u32(row) - little_u32(scene->mesh_rows)) / RN_STAGE_VERTEX_STRIDE;
    *vertex_count = little_u32(row + 4);
    return true;
}

bool rn_stage_scene_index_range(const rn_stage_scene *scene, uint32_t mesh,
                                uint32_t *first_index, uint32_t *index_count) {
    if (!scene->indices || mesh >= scene->mesh_count) return false;
    const uint8_t *row = scene->mesh_rows + mesh * scene->mesh_stride;
    *first_index = (little_u32(row + 8) - little_u32(scene->mesh_rows + 8)) / RN_STAGE_INDEX_STRIDE;
    *index_count = little_u32(row + 12);
    return true;
}

bool rn_stage_scene_overlap(const rn_stage_scene *scene, rn_stage_aabb query, uint32_t *hit) {
    if (!nonempty(query)) return false;
    for (uint32_t i = 0; i < scene->collider_count; ++i) {
        const rn_stage_aabb box = read_aabb(scene->colliders + i * RN_STAGE_COLLIDER_STRIDE);
        if (query.min_x < box.max_x && query.max_x > box.min_x &&
            query.min_y < box.max_y && query.max_y > box.min_y) {
            if (hit) *hit = i;
            return true;
        }
    }
    return false;
}
