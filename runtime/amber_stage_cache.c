#include "amber_stage_cache.h"

#include <string.h>

bool rn_stage_cache_init(rn_stage_cache *cache, rn_stage_slot *slots, size_t capacity,
                         size_t byte_budget, rn_stage_release_fn release, void *context) {
    if (!cache || !slots || !capacity || capacity > SIZE_MAX / sizeof(*slots) || !release) return false;
    *cache = (rn_stage_cache){
        .slots = slots, .capacity = capacity, .byte_budget = byte_budget,
        .release = release, .context = context,
    };
    return true;
}

static size_t find_stage(const rn_stage_cache *cache, uint64_t id) {
    for (size_t i = 0; i < cache->count; ++i) {
        if (cache->slots[i].id == id) return i;
    }
    return cache->count;
}

bool rn_stage_cache_contains(const rn_stage_cache *cache, uint64_t id) {
    return find_stage(cache, id) != cache->count;
}

/* The array stays ordered from least to most recently used. */
static rn_stage_slot take_stage(rn_stage_cache *cache, size_t index) {
    const rn_stage_slot slot = cache->slots[index];
    --cache->count;
    if (index < cache->count) {
        memmove(cache->slots + index, cache->slots + index + 1,
                (cache->count - index) * sizeof(*cache->slots));
    }
    return slot;
}

static void evict_stage(rn_stage_cache *cache, size_t index) {
    const rn_stage_slot slot = take_stage(cache, index);
    cache->bytes -= slot.bytes;
    cache->release(cache->context, slot.resource);
}

rn_stage_admission rn_stage_cache_admit(rn_stage_cache *cache, uint64_t id, void *resource, size_t bytes) {
    if (!resource) return RN_STAGE_INVALID;
    if (find_stage(cache, id) != cache->count) return RN_STAGE_ALREADY_PRESENT;
    for (size_t i = 0; i < cache->count; ++i) {
        if (cache->slots[i].resource == resource) return RN_STAGE_INVALID;
    }

    size_t pinned_bytes = 0;
    if (cache->active) {
        pinned_bytes = cache->slots[find_stage(cache, cache->active_id)].bytes;
        if (cache->capacity == 1) return RN_STAGE_NO_ROOM;
    }
    if (bytes > cache->byte_budget - pinned_bytes) return RN_STAGE_NO_ROOM;

    while (cache->count == cache->capacity || bytes > cache->byte_budget - cache->bytes) {
        size_t victim = 0;
        if (cache->active && cache->slots[0].id == cache->active_id) victim = 1;
        evict_stage(cache, victim);
    }
    cache->slots[cache->count++] = (rn_stage_slot){ .id = id, .bytes = bytes, .resource = resource };
    cache->bytes += bytes;
    return RN_STAGE_ADMITTED;
}

void *rn_stage_cache_activate(rn_stage_cache *cache, uint64_t id) {
    const size_t index = find_stage(cache, id);
    if (index == cache->count) return NULL;
    const rn_stage_slot hit = take_stage(cache, index);
    cache->slots[cache->count++] = hit;
    cache->active = true;
    cache->active_id = id;
    return hit.resource;
}

void rn_stage_cache_deactivate(rn_stage_cache *cache) {
    cache->active = false;
}

void rn_stage_cache_clear(rn_stage_cache *cache) {
    rn_stage_cache_deactivate(cache);
    while (cache->count) evict_stage(cache, cache->count - 1);
}
