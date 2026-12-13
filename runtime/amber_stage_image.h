#ifndef RAN_AMBER_STAGE_IMAGE_H
#define RAN_AMBER_STAGE_IMAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum { RN_STAGE_IMAGE_LIMIT = 1024 * 1024, RN_STAGE_VERTEX_STRIDE = 8, RN_STAGE_INDEX_STRIDE = 4,
       RN_STAGE_COLLIDER_STRIDE = 16, RN_STAGE_TEXEL_STRIDE = 4, RN_STAGE_TEXTURE_MAX_SIDE = 512 };

typedef enum {
    RN_STAGE_IMAGE_OK,
    RN_STAGE_IMAGE_INVALID,
    RN_STAGE_IMAGE_UNSUPPORTED_VERSION,
} rn_stage_image_status;

/* Read-only views borrow the original bytes, which must stay alive and unchanged. */
typedef struct {
    const uint8_t *bytes;
    uint32_t version, scene_count;
    uint32_t scene_table, scene_stride, mesh_table, mesh_stride;
} rn_stage_image;

typedef struct {
    const uint8_t *vertices;
    size_t vertex_bytes;
    const uint8_t *indices; /* NULL for non-indexed v1; otherwise little-endian u32. */
    size_t index_bytes;
    const uint8_t *mesh_rows;
    uint32_t mesh_count, mesh_stride;
    const uint8_t *colliders; /* Borrowed little-endian AABBs; NULL when absent. */
    uint32_t collider_count;
    const uint8_t *texture; /* Borrowed, tightly packed RGBA8; NULL when absent. */
    size_t texture_bytes;
    uint32_t texture_width, texture_height;
} rn_stage_scene;

/* Validates the entire image and only assigns *out on success. */
rn_stage_image_status rn_stage_image_open(rn_stage_image *out, const uint8_t *bytes, size_t size);
bool rn_stage_image_find(const rn_stage_image *image, uint32_t id, rn_stage_scene *out);
/* Mesh vertex range relative to the scene's packed vertex buffer. */
bool rn_stage_scene_draw_range(const rn_stage_scene *scene, uint32_t mesh,
                               uint32_t *first_vertex, uint32_t *vertex_count);

/* Indexed mesh range relative to the scene's packed index buffer. Indices
 * are mesh-local; add the draw range's first_vertex when drawing. */
bool rn_stage_scene_index_range(const rn_stage_scene *scene, uint32_t mesh,
                                uint32_t *first_index, uint32_t *index_count);

typedef struct {
    int32_t min_x, min_y, max_x, max_y;
} rn_stage_aabb;

/* Return the first overlapping collider in image order. Uses half-open
 * bounds; edge contact and an empty/inverted query are not overlaps.
 * If non-NULL, hit is assigned only on success (scene-local index). */
bool rn_stage_scene_overlap(const rn_stage_scene *scene, rn_stage_aabb query, uint32_t *hit);

#endif
