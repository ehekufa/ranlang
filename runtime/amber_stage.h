#ifndef RAN_AMBER_STAGE_H
#define RAN_AMBER_STAGE_H

#include "amber_stage_cache.h"
#include "amber_stage_image.h"

/* On success return a fresh, owned resource and set *bytes. On failure
 * return NULL and clean up any partial work. The view pointer is temporary;
 * its underlying image bytes are borrowed for the stage's lifetime. */
typedef void *(*rn_stage_prepare_fn)(void *context, uint32_t id,
                                    const rn_stage_scene *scene, size_t *bytes);

typedef struct {
    uint32_t id;
    rn_stage_scene scene;
    void *resource;
} rn_stage_active;

typedef enum {
    RN_STAGE_RESIDENT, /* Success: already in cache. */
    RN_STAGE_PREPARED, /* Success: prepared and admitted. */
    RN_STAGE_SCENE_NOT_FOUND,
    RN_STAGE_PREPARE_FAILED,
    RN_STAGE_CACHE_REJECTED,
} rn_stage_result;

/* Opt-in synchronous session over one validated image. Use on one thread;
 * callbacks must not reenter the session. All fields are implementation
 * details. Do not copy a live session or modify its cache directly. */
typedef struct {
    rn_stage_image image;
    rn_stage_cache cache;
    rn_stage_prepare_fn prepare;
    rn_stage_active current;
} rn_stage;

/* Borrows immutable image bytes, caller slot storage and callback context.
 * Do not reinitialize a live session. Release must honor backend fences. */
bool rn_stage_init(rn_stage *stage, const rn_stage_image *image,
                   rn_stage_slot *slots, size_t capacity, size_t byte_budget,
                   rn_stage_prepare_fn prepare, rn_stage_release_fn release, void *context);

/* Synchronously prepare a scene without switching to it. A hit leaves LRU
 * order unchanged. On a miss, a successful admission can evict inactive
 * entries. A preloaded entry is not pinned until activated. */
rn_stage_result rn_stage_preload(rn_stage *stage, uint32_t id);

/* Any unsuccessful switch leaves the previous active scene intact. The
 * backend may temporarily allocate outside the resident budget to prepare. */
rn_stage_result rn_stage_activate(rn_stage *stage, uint32_t id);

/* NULL before the first successful switch and after clear. The snapshot is
 * borrowed and is valid until the next successful switch or clear. */
const rn_stage_active *rn_stage_current(const rn_stage *stage);

/* Releases the active and all cached resources. The session is reusable
 * with the same image and configuration. */
void rn_stage_clear(rn_stage *stage);

#endif
