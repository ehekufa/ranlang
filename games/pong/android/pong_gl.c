#include "renderer.h"
#include "image.h"
#include <android/native_window_jni.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <stdlib.h>

typedef struct {
    ANativeWindow *window;
    EGLDisplay display;
    EGLContext context;
    EGLSurface surface;
    GLuint program, texture[2];
    uint32_t width[2], height[2];
    GLint tint;
} gl_state;
static gl_state gl;

static void close_gl(void) {
    if (gl.display != EGL_NO_DISPLAY) {
        eglMakeCurrent(gl.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (gl.surface != EGL_NO_SURFACE) eglDestroySurface(gl.display, gl.surface);
        if (gl.context != EGL_NO_CONTEXT) eglDestroyContext(gl.display, gl.context);
        eglTerminate(gl.display);
    }
    if (gl.window) ANativeWindow_release(gl.window);
    gl = (gl_state){0};
}

static GLuint shader(GLenum type, const char *text) {
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &text, NULL);
    glCompileShader(id);
    GLint ok;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) { glDeleteShader(id); return 0; }
    return id;
}

static bool open_gl(void) {
    static const EGLint cfg_attrs[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
    static const EGLint ctx_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE};
    gl.display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    EGLConfig config;
    EGLint count, visual;
    if (!gl.window || gl.display == EGL_NO_DISPLAY || !eglInitialize(gl.display, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API) ||
        !eglChooseConfig(gl.display, cfg_attrs, &config, 1, &count) || !count ||
        !eglGetConfigAttrib(gl.display, config, EGL_NATIVE_VISUAL_ID, &visual) ||
        ANativeWindow_setBuffersGeometry(gl.window, 0, 0, visual) < 0) return false;
    gl.surface = eglCreateWindowSurface(gl.display, config, gl.window, NULL);
    gl.context = eglCreateContext(gl.display, config, EGL_NO_CONTEXT, ctx_attrs);
    if (gl.surface == EGL_NO_SURFACE || gl.context == EGL_NO_CONTEXT ||
        !eglMakeCurrent(gl.display, gl.surface, gl.surface, gl.context)) return false;
    const GLuint vert = shader(GL_VERTEX_SHADER,
        "attribute vec2 pos; attribute vec2 tex; varying vec2 uv;"
        "void main(){uv=tex;gl_Position=vec4(pos,0.0,1.0);}");
    const GLuint frag = shader(GL_FRAGMENT_SHADER,
        "precision mediump float; varying vec2 uv; uniform sampler2D image; uniform vec4 tint;"
        "void main(){gl_FragColor=texture2D(image,uv)*tint;}");
    if (!vert || !frag) return false;
    gl.program = glCreateProgram();
    glAttachShader(gl.program, vert);
    glAttachShader(gl.program, frag);
    glBindAttribLocation(gl.program, 0, "pos");
    glBindAttribLocation(gl.program, 1, "tex");
    glLinkProgram(gl.program);
    glDeleteShader(vert);
    glDeleteShader(frag);
    GLint linked;
    glGetProgramiv(gl.program, GL_LINK_STATUS, &linked);
    if (!linked) return false;
    glUseProgram(gl.program);
    glUniform1i(glGetUniformLocation(gl.program, "image"), 0);
    gl.tint = glGetUniformLocation(gl.program, "tint");
    glEnableVertexAttribArray(0);
    glEnableVertexAttribArray(1);
    glEnable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glGenTextures(2, gl.texture);
    return glGetError() == GL_NO_ERROR;
}

static bool texture(JNIEnv *env, jstring path, unsigned i) {
    const char *name = (*env)->GetStringUTFChars(env, path, NULL);
    if (!name) return false;
    uint8_t *pixels = rn_texture_read_rgba(name, &gl.width[i], &gl.height[i]);
    (*env)->ReleaseStringUTFChars(env, path, name);
    if (!pixels) return false;
    glBindTexture(GL_TEXTURE_2D, gl.texture[i]);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, gl.width[i], gl.height[i], 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    free(pixels);
    return glGetError() == GL_NO_ERROR;
}

JNIEXPORT jboolean JNICALL Java_dev_ran_pong_MainActivity_glOpen(JNIEnv *env, jclass cls, jobject surface,
    jstring ball_path, jstring font_path) {
    (void)cls;
    gl.window = ANativeWindow_fromSurface(env, surface);
    if (open_gl() && texture(env, ball_path, 0) && texture(env, font_path, 1)) return JNI_TRUE;
    close_gl();
    return JNI_FALSE;
}

JNIEXPORT void JNICALL Java_dev_ran_pong_MainActivity_glClose(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
    close_gl();
}

static float channel(uint32_t rgba, unsigned shift) { return (float)((rgba >> shift) & 255u) / 255.0f; }
static void clear(uint32_t rgba) {
    glClearColor(channel(rgba, 24), channel(rgba, 16), channel(rgba, 8), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void quad(const jint *c) {
    const unsigned i = c[0] == pong_ball ? 0 : 1;
    const float x = c[1] * (2.0f / pong_width) - 1.0f, y = 1.0f - c[2] * (2.0f / pong_height);
    const float right = x + c[3] * (2.0f / pong_width), bottom = y - c[4] * (2.0f / pong_height);
    const float u = (float)c[5] / gl.width[i], v = (float)c[6] / gl.height[i];
    const float u1 = (float)(c[5] + c[7]) / gl.width[i], v1 = (float)(c[6] + c[8]) / gl.height[i];
    const GLfloat vertices[] = {x,y,u,v, right,y,u1,v, x,bottom,u,v1, right,bottom,u1,v1};
    const uint32_t rgba = (uint32_t)c[9];
    glBindTexture(GL_TEXTURE_2D, gl.texture[i]);
    glUniform4f(gl.tint, channel(rgba, 24), channel(rgba, 16), channel(rgba, 8), channel(rgba, 0));
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), vertices);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(GLfloat), vertices + 2);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

JNIEXPORT jint JNICALL Java_dev_ran_pong_MainActivity_glDraw(JNIEnv *env, jclass cls, jintArray list, jint count, jint background) {
    (void)cls;
    EGLint width, height;
    jint cmds[pong_draw_limit * pong_stride];
    if (!pong_read_frame(env, list, count, cmds) || !eglQuerySurface(gl.display, gl.surface, EGL_WIDTH, &width) ||
        !eglQuerySurface(gl.display, gl.surface, EGL_HEIGHT, &height)) return -1;
    if (width <= 0 || height <= 0) return 0;
    int w = width, h = height;
    if ((int64_t)width * pong_height > (int64_t)height * pong_width) w = height * pong_width / pong_height;
    else h = width * pong_height / pong_width;
    if (w <= 0 || h <= 0) return 0;
    const int ox = (width - w) / 2, oy = height - h - (height - h) / 2;
    glScissor(0, 0, width, height);
    clear(0);
    glViewport(ox, oy, w, h);
    glScissor(ox, oy, w, h);
    clear((uint32_t)background << 8);
    for (int i = 0; i < count; ++i) {
        const jint *c = cmds + i * pong_stride;
        if (c[0] == pong_rect) {
            const int x = c[1] * w / pong_width, y = c[2] * h / pong_height;
            const int right = (c[1] + c[3]) * w / pong_width, bottom = (c[2] + c[4]) * h / pong_height;
            glScissor(ox + x, oy + h - bottom, right - x, bottom - y);
            clear((uint32_t)c[9]);
        } else {
            glScissor(ox, oy, w, h);
            quad(c);
        }
    }
    return glGetError() == GL_NO_ERROR && eglSwapBuffers(gl.display, gl.surface) ? 1 : -1;
}
