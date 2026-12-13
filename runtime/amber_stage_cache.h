#ifndef RAN_AMBER_STAGE_CACHE_H
#define RAN_AMBER_STAGE_CACHE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Opt-in, render-thread cache. Caller owns the cache and slot storage;
 * fields are implementation details. A cache owns admitted resources. */
typedef void (*rn_stage_release_fn)(void *context, void *resource);

typedef struct {
    uint64_t id;
    size_t bytes;
    void *resource;
} rn_stage_slot;

typedef struct {
    rn_stage_slot *slots;
    size_t capacity, count, byte_budget, bytes;
    rn_stage_release_fn release;
    void *context;
    uint64_t active_id;
    bool active;
} rn_stage_cache;

typedef enum {
    RN_STAGE_ADMITTED,
    RN_STAGE_ALREADY_PRESENT,
    RN_STAGE_NO_ROOM,
    RN_STAGE_INVALID,
} rn_stage_admission;

/* Start with an empty cache. Do not reinitialize a cache with live entries. */
bool rn_stage_cache_init(rn_stage_cache *cache, rn_stage_slot *slots, size_t capacity,
                         size_t byte_budget, rn_stage_release_fn release, void *context);

/* On success ownership transfers to the cache; otherwise it stays with the
 * caller and no entries are evicted. A resource may be admitted only once.
 * bytes is a caller estimate (not a driver query). The active entry is pinned. */
rn_stage_admission rn_stage_cache_admit(rn_stage_cache *cache, uint64_t id, void *resource, size_t bytes);

/* A non-mutating lookup: does not activate or change LRU order. */
bool rn_stage_cache_contains(const rn_stage_cache *cache, uint64_t id);

/* Activate and mark a hit most recently used. A miss leaves the active entry
 * unchanged. The returned pointer is borrowed while the entry stays resident. */
void *rn_stage_cache_activate(rn_stage_cache *cache, uint64_t id);
void rn_stage_cache_deactivate(rn_stage_cache *cache);

/* Release every resource (including the active one) and leave an empty usable
 * cache. Release callbacks must not reenter the cache. The caller/backend
 * must keep GPU resources alive until in-flight commands have completed. */
void rn_stage_cache_clear(rn_stage_cache *cache);

#endif
