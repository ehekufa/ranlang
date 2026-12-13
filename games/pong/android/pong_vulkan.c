#include "surface.h"
#include "offscreen.h"
#include "renderer.h"
#include <android/bitmap.h>

int64_t rn_vk_window_close(void);
int64_t rn_vk_window_enable_sprites(const char *, const char *);
int64_t rn_vk_window_texture(const char *);
int64_t rn_vk_window_begin(int64_t);
int64_t rn_vk_window_rect(int64_t, int64_t, int64_t, int64_t, int64_t);
int64_t rn_vk_window_sprite_tinted(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);
static int64_t ball, font;

/* Android Vulkan renders to an image, not a platform swapchain. The shared
 * draw core still links these platform hooks for its desktop entry points. */
bool rn_vk_platform_open(int w, int h, const char *title) { (void)w; (void)h; (void)title; return false; }
void rn_vk_platform_close(void) {}
const char *const *rn_vk_platform_extensions(uint32_t *count) { *count = 0; return NULL; }
VkResult rn_vk_platform_surface(VkInstance instance, VkSurfaceKHR *surface) {
    (void)instance; (void)surface; return VK_ERROR_EXTENSION_NOT_PRESENT;
}
VkExtent2D rn_vk_platform_extent(void) { return (VkExtent2D){0, 0}; }
bool rn_vk_platform_poll(void) { return false; }
bool rn_vk_platform_key(int64_t key) { (void)key; return false; }
void rn_vk_platform_resize(int w, int h) { (void)w; (void)h; }

JNIEXPORT jint JNICALL Java_dev_ran_pong_MainActivity_vkOpen(JNIEnv *env, jclass cls,
    jstring ball_path, jstring font_path, jstring vert_path, jstring frag_path) {
    (void)cls;
    const char *paths[4] = {0};
    const jstring values[] = {ball_path, font_path, vert_path, frag_path};
    int status = -1;
    for (unsigned i = 0; i < 4; ++i) {
        paths[i] = (*env)->GetStringUTFChars(env, values[i], NULL);
        if (!paths[i]) goto done;
    }
    if (!rn_vk_offscreen_open(pong_width, pong_height)) goto done;
    status = -2;
    if (!rn_vk_window_enable_sprites(paths[2], paths[3])) goto done;
    ball = rn_vk_window_texture(paths[0]);
    font = rn_vk_window_texture(paths[1]);
    if (ball > 0 && font > 0) status = 1;
done:
    for (unsigned i = 0; i < 4; ++i) if (paths[i]) (*env)->ReleaseStringUTFChars(env, values[i], paths[i]);
    if (status != 1) rn_vk_window_close();
    return status;
}

JNIEXPORT void JNICALL Java_dev_ran_pong_MainActivity_vkClose(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    rn_vk_window_close();
}

JNIEXPORT jint JNICALL Java_dev_ran_pong_MainActivity_vkDraw(JNIEnv *env, jclass cls, jintArray list, jint count, jint background, jobject bitmap) {
    (void)cls;
    jint cmds[pong_draw_limit * pong_stride];
    if (!pong_read_frame(env, list, count, cmds) || !rn_vk_window_begin(background)) return -1;
    for (int i = 0; i < count; ++i) {
        const jint *c = cmds + i * pong_stride;
        const uint32_t rgba = (uint32_t)c[9];
        if (c[0] == pong_rect) {
            if (!rn_vk_window_rect(c[1], c[2], c[3], c[4], rgba >> 8)) return -1;
        } else {
            const int64_t region = (((int64_t)c[8] * 4096 + c[7]) * 4096 + c[6]) * 4096 + c[5];
            const int64_t extent = (int64_t)c[4] * 16384 + c[3];
            if (!rn_vk_window_sprite_tinted(c[0] == pong_ball ? ball : font, c[1], c[2], extent, region, rgba)) return -1;
        }
    }
    AndroidBitmapInfo info;
    void *pixels;
    if (!bitmap || AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width != pong_width || info.height != pong_height ||
        AndroidBitmap_lockPixels(env, bitmap, &pixels) != ANDROID_BITMAP_RESULT_SUCCESS) return -1;
    const jint result = (jint)rn_vk_offscreen_read(pixels, info.stride);
    if (AndroidBitmap_unlockPixels(env, bitmap) != ANDROID_BITMAP_RESULT_SUCCESS) return -1;
    return result;
}
