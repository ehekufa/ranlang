#include "amber_stage.h"

bool rn_stage_init(rn_stage *stage, const rn_stage_image *image,
                   rn_stage_slot *slots, size_t capacity, size_t byte_budget,
                   rn_stage_prepare_fn prepare, rn_stage_release_fn release, void *context) {
    rn_stage_cache cache;
    if (!stage || !image || !prepare ||
        !rn_stage_cache_init(&cache, slots, capacity, byte_budget, release, context)) return false;
    *stage = (rn_stage){.image = *image, .cache = cache, .prepare = prepare};
    return true;
}

static rn_stage_result ensure_resident(rn_stage *stage, uint32_t id, rn_stage_scene *scene) {
    if (!rn_stage_image_find(&stage->image, id, scene)) return RN_STAGE_SCENE_NOT_FOUND;
    if (rn_stage_cache_contains(&stage->cache, id)) return RN_STAGE_RESIDENT;

    size_t bytes = 0;
    void *resource = stage->prepare(stage->cache.context, id, scene, &bytes);
    if (!resource) return RN_STAGE_PREPARE_FAILED;
    if (rn_stage_cache_admit(&stage->cache, id, resource, bytes) != RN_STAGE_ADMITTED) {
        stage->cache.release(stage->cache.context, resource);
        return RN_STAGE_CACHE_REJECTED;
    }
    return RN_STAGE_PREPARED;
}

rn_stage_result rn_stage_preload(rn_stage *stage, uint32_t id) {
    rn_stage_scene scene;
    return ensure_resident(stage, id, &scene);
}

rn_stage_result rn_stage_activate(rn_stage *stage, uint32_t id) {
    rn_stage_active next = {.id = id};
    const rn_stage_result result = ensure_resident(stage, id, &next.scene);
    if (result == RN_STAGE_RESIDENT || result == RN_STAGE_PREPARED) {
        next.resource = rn_stage_cache_activate(&stage->cache, id);
        stage->current = next;
    }
    return result;
}

const rn_stage_active *rn_stage_current(const rn_stage *stage) {
    return stage->current.resource ? &stage->current : NULL;
}

void rn_stage_clear(rn_stage *stage) {
    stage->current = (rn_stage_active){0};
    rn_stage_cache_clear(&stage->cache);
}
