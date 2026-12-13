#include <jni.h>
#include <stdint.h>

int ran_pong_frame(int argc, char **argv);

/* All calls run synchronously on Android's UI thread. Slots 1–6 are
 * persistent game state; the others are inputs for this frame. */
static int64_t frame[10];
static int64_t phase;

int64_t pong_host_read(int64_t index) {
    return index >= 0 && index < 10 ? frame[index] : 0;
}

int64_t pong_host_write(int64_t left, int64_t right, int64_t x, int64_t y, int64_t motion, int64_t score) {
    frame[1] = left;
    frame[2] = right;
    frame[3] = x;
    frame[4] = y;
    frame[5] = motion;
    frame[6] = score;
    return 1;
}

JNIEXPORT void JNICALL Java_dev_ran_pong_MainActivity_advance(
    JNIEnv *env, jclass activity, jintArray out, jint target, jint steps, jboolean reset) {
    (void)activity;
    static char app[] = "ran-pong";
    static char *argv[] = {app, NULL};
    if (steps < 0 || steps > 6 || (*env)->GetArrayLength(env, out) < 6) return;
    if (reset) phase = 0;
    frame[0] = reset;
    frame[7] = target;
    frame[8] = steps;
    frame[9] = phase;
    ran_pong_frame(1, argv);
    phase = (phase + steps) % 2;
    const jint pose[] = {frame[1], frame[2], frame[3], frame[4], frame[6] / 10, frame[6] % 10};
    (*env)->SetIntArrayRegion(env, out, 0, 6, pose);
}
