#include "amber_stage.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { scene_count = 3, fixture_capacity = 512 };

static void put(uint8_t *p, uint32_t value) {
    for (unsigned i = 0; i < 4; ++i) p[i] = (uint8_t)(value >> (8 * i));
}

/* One triangle per scene; v3 adds AABBs, v4 pixels (except in scene 2). */
static size_t fixture(uint8_t *bytes, unsigned version) {
    const unsigned header = 28 + version * 4;
    const unsigned scene_stride = version == 4 ? 36 : (version == 3 ? 24 : 16);
    const unsigned mesh_stride = version == 1 ? 8 : 16;
    const unsigned mesh_table = header + scene_count * scene_stride;
    const unsigned vertices = mesh_table + scene_count * mesh_stride;
    const unsigned indices = vertices + scene_count * 24;
    const unsigned colliders = indices + (version >= 2 ? scene_count * 12 : 0);
    const unsigned textures = colliders + (version >= 3 ? scene_count * 16 : 0);
    const unsigned size = textures + (version == 4 ? 16 : 0);
    memset(bytes, 0, size);
    memcpy(bytes, "RNAS", 4);
    put(bytes + 4, version);
    put(bytes + 8, size);
    put(bytes + 12, scene_count);
    put(bytes + 16, scene_count);
    put(bytes + 20, header);
    put(bytes + 24, mesh_table);
    put(bytes + 28, vertices);
    if (version >= 2) put(bytes + 32, indices);
    if (version >= 3) put(bytes + 36, colliders);
    if (version == 4) put(bytes + 40, textures);
    for (unsigned i = 0; i < scene_count; ++i) {
        uint8_t *scene = bytes + header + i * scene_stride;
        uint8_t *mesh = bytes + mesh_table + i * mesh_stride;
        put(scene, i + 1);
        put(scene + 4, i);
        put(scene + 8, 1);
        put(mesh, vertices + i * 24);
        put(mesh + 4, 3);
        if (version >= 2) {
            put(mesh + 8, indices + i * 12);
            put(mesh + 12, 3);
            put(bytes + indices + i * 12 + 4, 1);
            put(bytes + indices + i * 12 + 8, 2);
        }
        if (version >= 3) {
            uint8_t *box = bytes + colliders + i * 16;
            put(scene + 16, colliders + i * 16);
            put(scene + 20, 1);
            put(box, (uint32_t)(-10 + (int)i * 20));
            put(box + 8, i * 20);
            put(box + 12, 10);
        }
        if (version == 4) {
            const unsigned start = textures + (i ? 8 : 0);
            put(scene + 24, start);
            if (i != 1) {
                put(scene + 28, 2);
                put(scene + 32, 1);
                bytes[start] = (uint8_t)(100 + i);
            }
        }
    }
    return size;
}

static void check_images(void) {
    uint8_t bytes[fixture_capacity], bad[fixture_capacity];
    for (unsigned version = 1; version <= 4; ++version) {
        const size_t size = fixture(bytes, version);
        rn_stage_image image;
        rn_stage_scene view;
        uint32_t first, count;
        assert(rn_stage_image_open(&image, bytes, size) == RN_STAGE_IMAGE_OK && image.version == version);
        assert(rn_stage_image_find(&image, 3, &view) && view.mesh_count == 1);
        assert(rn_stage_scene_draw_range(&view, 0, &first, &count) && first == 0 && count == 3);
        assert(rn_stage_scene_index_range(&view, 0, &first, &count) == (version >= 2));
        if (version >= 2) assert(first == 0 && count == 3);
        assert(view.collider_count == (version >= 3));
        if (version == 4) {
            assert(view.texture_width == 2 && view.texture_height == 1 && view.texture_bytes == 8);
            assert(view.texture == bytes + size - 8 && view.texture[0] == 102);
            assert(rn_stage_image_find(&image, 2, &view) && !view.texture && !view.texture_bytes &&
                   !view.texture_width && !view.texture_height);
        } else assert(!view.texture && !view.texture_bytes);
        for (size_t n = 0; n < size; ++n) assert(rn_stage_image_open(&image, bytes, n) != RN_STAGE_IMAGE_OK);
        memcpy(bad, bytes, size);
        put(bad + 4, 5);
        assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_UNSUPPORTED_VERSION);
        put(bad + 4, version);
        if (version >= 2) {
            const size_t index_end = size - (version >= 3 ? scene_count * 16 : 0) - (version == 4 ? 16 : 0);
            put(bad + index_end - 4, 3);
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + index_end - 4, 2);
            put(bad + 32, 0);
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
        }
        if (version == 3) {
            memcpy(bad, bytes, size);
            put(bad + size - 4, 0); /* Empty last collider. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + size - 4, 10);
            put(bad + 60, UINT32_MAX); /* First scene box count. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
        }
        if (version == 4) {
            const unsigned row = 44, texture_start = (unsigned)size - 16;
            memcpy(bad, bytes, size);
            put(bad + 40, texture_start - 4); /* Collisions overlap textures. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + 40, texture_start);
            put(bad + row + 24, texture_start + 4); /* Texture gap. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + row + 24, texture_start);
            put(bad + row + 28, 0); /* Half-empty dimensions. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + row + 28, UINT32_MAX);
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
            put(bad + row + 28, 512); /* Valid width, not enough texels. */
            assert(rn_stage_image_open(&image, bad, size) == RN_STAGE_IMAGE_INVALID);
        }
        assert(image.bytes == bytes && image.version == version);
    }
}

typedef struct {
    bool fail;
    size_t bytes;
    unsigned prepared, released;
    uint32_t live[3], last_released;
} backend;

static void *prepare(void *context, uint32_t id, const rn_stage_scene *scene, size_t *bytes) {
    backend *b = context;
    ++b->prepared;
    assert(scene->collider_count == 1);
    if (b->fail) return NULL;
    for (unsigned i = 0; i < 3; ++i) {
        if (b->live[i]) continue;
        *bytes = b->bytes;
        b->live[i] = id;
        return &b->live[i];
    }
    assert(false);
    return NULL;
}

static void release(void *context, void *resource) {
    backend *b = context;
    uint32_t *id = resource;
    assert(*id);
    b->last_released = *id;
    *id = 0;
    ++b->released;
}

static void check_switches(void) {
    uint8_t bytes[fixture_capacity];
    const size_t size = fixture(bytes, 3);
    rn_stage_image image;
    rn_stage stage;
    rn_stage_slot slots[2];
    backend b = {.bytes = 20};
    const rn_stage_aabb probe = {-5, 0, 0, 1};
    const rn_stage_aabb edge = {0, 0, 1, 1};
    assert(rn_stage_image_open(&image, bytes, size) == RN_STAGE_IMAGE_OK);
    assert(rn_stage_init(&stage, &image, slots, 2, 40, prepare, release, &b));
    assert(!rn_stage_current(&stage));
    assert(rn_stage_activate(&stage, 1) == RN_STAGE_PREPARED);
    const rn_stage_active *active = rn_stage_current(&stage);
    assert(active && active->id == 1);
    void *original = active->resource;
    assert(rn_stage_scene_overlap(&active->scene, probe, NULL));
    assert(!rn_stage_scene_overlap(&active->scene, edge, NULL));
    assert(rn_stage_activate(&stage, 2) == RN_STAGE_PREPARED);
    assert(rn_stage_current(&stage)->id == 2 && !rn_stage_scene_overlap(&rn_stage_current(&stage)->scene, probe, NULL));
    assert(rn_stage_activate(&stage, 1) == RN_STAGE_RESIDENT && b.prepared == 2);
    assert(rn_stage_activate(&stage, 99) == RN_STAGE_SCENE_NOT_FOUND && b.prepared == 2);
    b.fail = true;
    assert(rn_stage_activate(&stage, 3) == RN_STAGE_PREPARE_FAILED && b.prepared == 3 && b.released == 0);
    b.fail = false;
    b.bytes = 21;
    assert(rn_stage_activate(&stage, 3) == RN_STAGE_CACHE_REJECTED && b.released == 1 && b.last_released == 3);
    active = rn_stage_current(&stage);
    assert(active->id == 1 && active->resource == original && rn_stage_scene_overlap(&active->scene, probe, NULL));
    assert(rn_stage_activate(&stage, 2) == RN_STAGE_RESIDENT); /* Rejection didn't evict. */
    b.bytes = 20;
    assert(rn_stage_activate(&stage, 3) == RN_STAGE_PREPARED && b.last_released == 1 && b.released == 2);
    assert(rn_stage_current(&stage)->id == 3);
    rn_stage_clear(&stage);
    assert(!rn_stage_current(&stage) && b.released == 4);
    rn_stage_clear(&stage);
    assert(rn_stage_activate(&stage, 1) == RN_STAGE_PREPARED);
    rn_stage_clear(&stage);
    assert(b.released == 5);
}

static void check_preload(void) {
    uint8_t bytes[fixture_capacity];
    const size_t size = fixture(bytes, 3);
    rn_stage_image image;
    rn_stage stage;
    rn_stage_slot slots[2];
    backend b = {.bytes = 20};
    const rn_stage_aabb probe = {-5, 0, 0, 1};
    assert(rn_stage_image_open(&image, bytes, size) == RN_STAGE_IMAGE_OK);
    assert(rn_stage_init(&stage, &image, slots, 2, 40, prepare, release, &b));
    assert(rn_stage_preload(&stage, 99) == RN_STAGE_SCENE_NOT_FOUND && b.prepared == 0);
    assert(rn_stage_preload(&stage, 1) == RN_STAGE_PREPARED && !rn_stage_current(&stage));
    assert(rn_stage_activate(&stage, 1) == RN_STAGE_RESIDENT && b.prepared == 1);
    const rn_stage_active *a = rn_stage_current(&stage);
    void *const original = a->resource;

    assert(rn_stage_preload(&stage, 2) == RN_STAGE_PREPARED);
    assert(rn_stage_preload(&stage, 2) == RN_STAGE_RESIDENT && b.prepared == 2);
    assert(a == rn_stage_current(&stage) && a->id == 1 && a->resource == original);
    assert(rn_stage_scene_overlap(&a->scene, probe, NULL));
    assert(rn_stage_activate(&stage, 2) == RN_STAGE_RESIDENT && b.prepared == 2);
    assert(!rn_stage_scene_overlap(&rn_stage_current(&stage)->scene, probe, NULL));
    assert(rn_stage_activate(&stage, 1) == RN_STAGE_RESIDENT && b.prepared == 2);

    b.fail = true;
    assert(rn_stage_preload(&stage, 3) == RN_STAGE_PREPARE_FAILED && b.prepared == 3 && b.released == 0);
    b.fail = false;
    b.bytes = 21;
    assert(rn_stage_preload(&stage, 3) == RN_STAGE_CACHE_REJECTED && b.prepared == 4);
    assert(b.released == 1 && b.last_released == 3);
    assert(rn_stage_preload(&stage, 2) == RN_STAGE_RESIDENT && b.prepared == 4);
    b.bytes = 20;
    assert(rn_stage_preload(&stage, 3) == RN_STAGE_PREPARED && b.prepared == 5);
    assert(b.released == 2 && b.last_released == 2);
    a = rn_stage_current(&stage);
    assert(a->id == 1 && a->resource == original && rn_stage_scene_overlap(&a->scene, probe, NULL));
    rn_stage_clear(&stage);
    assert(!rn_stage_current(&stage) && b.released == 4);
}

int main(void) {
    check_images();
    check_switches();
    check_preload();
    puts("Amber Stage CPU: v1-v4 images, activation and preload verified");
}
