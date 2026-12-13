#ifndef PONG_RENDERER_H
#define PONG_RENDERER_H
#include <jni.h>
#include <stdbool.h>
#include <stdint.h>

enum { pong_width = 320, pong_height = 180, pong_stride = 10, pong_draw_limit = 256 };
enum { pong_rect, pong_ball, pong_font };

/* Each item: texture (0 for rectangle), x/y/w/h, source x/y/w/h, RRGGBBAA. */
static inline bool pong_read_frame(JNIEnv *env, jintArray list, jint count, jint *out) {
    if (!list || count < 0 || count > pong_draw_limit || (*env)->GetArrayLength(env, list) < count * pong_stride) return false;
    (*env)->GetIntArrayRegion(env, list, 0, count * pong_stride, out);
    return !(*env)->ExceptionCheck(env);
}
#endif
