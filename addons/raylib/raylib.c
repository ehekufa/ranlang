/* Small, scalar C ABI for the optional Ran desktop Raylib library. */
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <raylib.h>
#include <rlgl.h>

#define RAN_RAY_ASSETS 64
#define RAN_RAY_MAX_SIZE 8192

enum AssetKind { TEXTURE, FONT, SOUND, MODEL };
struct Asset {
    int64_t id;
    enum AssetKind kind;
    union { Texture2D texture; Font font; Sound sound; Model model; } value;
};
static struct Asset assets[RAN_RAY_ASSETS];
static int64_t next_id = 1;
static bool drawing, owns_window, owns_audio, owns_camera;
static Camera3D pending_camera;

static bool ready(void) { return owns_window && IsWindowReady(); }

static bool coordinate(int64_t n) { return n >= -32768 && n <= 32768; }
static bool size(int64_t n) { return n >= 1 && n <= RAN_RAY_MAX_SIZE; }
static bool color_ok(int64_t rgba) { return rgba >= 0 && rgba <= UINT32_MAX; }
static Color color(int64_t rgba) {
    uint32_t value = (uint32_t)rgba;
    return (Color){ (uint8_t)(value >> 24), (uint8_t)(value >> 16), (uint8_t)(value >> 8), (uint8_t)value };
}

static struct Asset *slot(void) {
    if (!ready() || drawing || next_id == INT64_MAX) return NULL;
    for (int i = 0; i < RAN_RAY_ASSETS; ++i) if (!assets[i].id) return &assets[i];
    return NULL;
}

static struct Asset *asset(int64_t id, enum AssetKind kind) {
    if (id <= 0) return NULL;
    for (int i = 0; i < RAN_RAY_ASSETS; ++i) {
        if (assets[i].id == id && assets[i].kind == kind) return &assets[i];
    }
    return NULL;
}

static void release(struct Asset *entry) {
    switch (entry->kind) {
        case TEXTURE: UnloadTexture(entry->value.texture); break;
        case FONT: UnloadFont(entry->value.font); break;
        case SOUND: UnloadSound(entry->value.sound); break;
        case MODEL: UnloadModel(entry->value.model); break;
    }
    entry->id = 0;
}

int64_t rn_ray_open(int64_t width, int64_t height, const char *title, int64_t fps) {
    if (owns_window || IsWindowReady() || !size(width) || !size(height) || fps < 1 || fps > 1000) return 0;
    InitWindow((int)width, (int)height, title);
    if (!IsWindowReady()) return 0;
    owns_window = true;
    SetTargetFPS((int)fps);
    return 1;
}

int64_t rn_ray_close(void) {
    if (!ready()) return 0;
    if (drawing) { EndDrawing(); drawing = false; }
    for (int i = 0; i < RAN_RAY_ASSETS; ++i) if (assets[i].id) release(&assets[i]);
    if (owns_audio && IsAudioDeviceReady()) CloseAudioDevice();
    owns_audio = false;
    if (owns_camera) { EndMode3D(); owns_camera = false; }
    CloseWindow();
    owns_window = false;
    return 1;
}

int64_t rn_ray_should_close(void) { return !ready() || WindowShouldClose(); }
int64_t rn_ray_key_down(int64_t key) { return ready() && key > 0 && key < 512 && IsKeyDown((int)key); }
int64_t rn_ray_key_pressed(void) { return ready() ? GetKeyPressed() : 0; }
int64_t rn_ray_mouse_down(void) { return ready() && IsMouseButtonDown(MOUSE_BUTTON_LEFT); }
int64_t rn_ray_mouse_x(void) { return ready() ? GetMouseX() : 0; }
int64_t rn_ray_mouse_y(void) { return ready() ? GetMouseY() : 0; }

int64_t rn_ray_begin(int64_t rgba) {
    if (!ready() || drawing || !color_ok(rgba)) return 0;
    BeginDrawing();
    ClearBackground(color(rgba));
    drawing = true;
    return 1;
}

int64_t rn_ray_end(void) {
    if (!drawing) return 0;
    EndDrawing();
    drawing = false;
    return 1;
}

int64_t rn_ray_rectangle(int64_t x, int64_t y, int64_t w, int64_t h, int64_t rgba) {
    if (!drawing || !coordinate(x) || !coordinate(y) || !size(w) || !size(h) || !color_ok(rgba)) return 0;
    DrawRectangle((int)x, (int)y, (int)w, (int)h, color(rgba));
    return 1;
}

int64_t rn_ray_text(const char *text, int64_t x, int64_t y, int64_t pixels, int64_t rgba) {
    if (!drawing || !coordinate(x) || !coordinate(y) || !size(pixels) || !color_ok(rgba)) return 0;
    DrawText(text, (int)x, (int)y, (int)pixels, color(rgba));
    return 1;
}

int64_t rn_ray_load_texture(const char *path) {
    struct Asset *entry = slot();
    if (!entry || !*path) return 0;
    Texture2D texture = LoadTexture(path);
    if (!IsTextureValid(texture)) return 0;
    *entry = (struct Asset){ .id = next_id++, .kind = TEXTURE, .value.texture = texture };
    return entry->id;
}

int64_t rn_ray_texture(int64_t id, int64_t x, int64_t y, int64_t rgba) {
    struct Asset *entry = asset(id, TEXTURE);
    if (!drawing || !entry || !coordinate(x) || !coordinate(y) || !color_ok(rgba)) return 0;
    DrawTexture(entry->value.texture, (int)x, (int)y, color(rgba));
    return 1;
}

int64_t rn_ray_load_font(const char *path) {
    struct Asset *entry = slot();
    if (!entry || !*path) return 0;
    Font font = LoadFont(path);
    if (!IsFontValid(font) || font.texture.id == GetFontDefault().texture.id) return 0;
    if (!IsTextureValid(font.texture)) { UnloadFont(font); return 0; }
    *entry = (struct Asset){ .id = next_id++, .kind = FONT, .value.font = font };
    return entry->id;
}

int64_t rn_ray_font_text(int64_t id, const char *text, int64_t x, int64_t y, int64_t pixels, int64_t rgba) {
    struct Asset *entry = asset(id, FONT);
    if (!drawing || !entry || !coordinate(x) || !coordinate(y) || !size(pixels) || !color_ok(rgba)) return 0;
    DrawTextEx(entry->value.font, text, (Vector2){ (float)x, (float)y }, (float)pixels, 1.0f, color(rgba));
    return 1;
}

int64_t rn_ray_load_sound(const char *path) {
    struct Asset *entry = slot();
    if (!entry || !*path) return 0;
    if (!IsAudioDeviceReady()) {
        InitAudioDevice();
        owns_audio = IsAudioDeviceReady();
    }
    if (!IsAudioDeviceReady()) return 0;
    Sound sound = LoadSound(path);
    if (!IsSoundValid(sound)) return 0;
    *entry = (struct Asset){ .id = next_id++, .kind = SOUND, .value.sound = sound };
    return entry->id;
}

int64_t rn_ray_play_sound(int64_t id) {
    struct Asset *entry = asset(id, SOUND);
    if (!entry || !IsAudioDeviceReady()) return 0;
    PlaySound(entry->value.sound);
    return 1;
}

int64_t rn_ray_drop(int64_t id) {
    if (drawing || id <= 0) return 0;
    for (int i = 0; i < RAN_RAY_ASSETS; ++i) {
        if (assets[i].id == id) { release(&assets[i]); return 1; }
    }
    return 0;
}

int64_t rn_ray_capture(const char *path) {
    if (!drawing || !*path) return 0;
    rlDrawRenderBatchActive();
    Image image = LoadImageFromScreen();
    if (!IsImageValid(image)) return 0;
    bool ok = ExportImage(image, path);
    UnloadImage(image);
    return ok;
}

int64_t rn_ray_load_model(const char *path) {
    struct Asset *entry = slot();
    if (!entry || !*path) return 0;
    Model model = LoadModel(path);
    if (!IsModelValid(model)) return 0;
    *entry = (struct Asset){ .id = next_id++, .kind = MODEL, .value.model = model };
    return entry->id;
}

int64_t rn_ray_drop_model(int64_t model_id) {
    if (drawing || model_id <= 0) return 0;
    for (int i = 0; i < RAN_RAY_ASSETS; ++i) {
        if (assets[i].id == model_id && assets[i].kind == MODEL) {
            release(&assets[i]);
            return 1;
        }
    }
    return 0;
}

// 3D camera setup
int64_t rn_ray_camera_position(int64_t x, int64_t y, int64_t z) {
    if (!drawing || owns_camera) return 0;
    pending_camera.position = (Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f };
    return 1;
}

int64_t rn_ray_camera_target(int64_t x, int64_t y, int64_t z) {
    if (!drawing || owns_camera) return 0;
    pending_camera.target = (Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f };
    return 1;
}

int64_t rn_ray_camera_up(int64_t x, int64_t y, int64_t z) {
    if (!drawing || owns_camera) return 0;
    pending_camera.up = (Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f };
    return 1;
}

int64_t rn_ray_camera_fovy(int64_t degrees) {
    if (!drawing || owns_camera || degrees <= 0 || degrees > 180000) return 0;
    pending_camera.fovy = degrees / 1000.0f;
    return 1;
}

int64_t rn_ray_begin_3d(int64_t projection) {
    if (!drawing || owns_camera) return 0;
    if (projection != 0 && projection != 1) return 0;
    pending_camera.projection = (int)projection;
    BeginMode3D(pending_camera);
    owns_camera = true;
    return 1;
}

int64_t rn_ray_end_3d(void) {
    if (!owns_camera) return 0;
    EndMode3D();
    owns_camera = false;
    return 1;
}

int64_t rn_ray_draw_model(int64_t model_id, int64_t pos_x, int64_t pos_y, int64_t pos_z) {
    struct Asset *entry = asset(model_id, MODEL);
    if (!drawing || !entry || !owns_camera) return 0;
    Vector3 position = { pos_x / 1000.0f, pos_y / 1000.0f, pos_z / 1000.0f };
    DrawModel(entry->value.model, position, 1.0f, WHITE);
    return 1;
}

// Primitive drawing with state. Sizes are in millimeters; converted to meters here.
static Vector3 pending_cube_size = { 1.0f, 1.0f, 1.0f };
static float pending_sphere_radius = 0.5f;

int64_t rn_ray_cube_size(int64_t w, int64_t h, int64_t l) {
    if (w <= 0 || h <= 0 || l <= 0 || w > 32000 || h > 32000 || l > 32000) return 0;
    pending_cube_size = (Vector3){ w / 1000.0f, h / 1000.0f, l / 1000.0f };
    return 1;
}

int64_t rn_ray_draw_cube(int64_t x, int64_t y, int64_t z, int64_t rgba) {
    if (!drawing || !owns_camera || !color_ok(rgba)) return 0;
    DrawCube((Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f },
             pending_cube_size.x, pending_cube_size.y, pending_cube_size.z, color(rgba));
    return 1;
}

int64_t rn_ray_draw_cube_wires(int64_t x, int64_t y, int64_t z, int64_t rgba) {
    if (!drawing || !owns_camera || !color_ok(rgba)) return 0;
    DrawCubeWires((Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f },
                  pending_cube_size.x, pending_cube_size.y, pending_cube_size.z, color(rgba));
    return 1;
}

int64_t rn_ray_sphere_radius(int64_t r) {
    if (r <= 0 || r > 32000) return 0;
    pending_sphere_radius = r / 1000.0f;
    return 1;
}

int64_t rn_ray_draw_sphere(int64_t x, int64_t y, int64_t z, int64_t rgba) {
    if (!drawing || !owns_camera || !color_ok(rgba)) return 0;
    DrawSphere((Vector3){ x / 1000.0f, y / 1000.0f, z / 1000.0f }, pending_sphere_radius, color(rgba));
    return 1;
}

int64_t rn_ray_draw_grid(int64_t slices, int64_t spacing) {
    if (!drawing || !owns_camera || slices < 1 || slices > 200 || spacing <= 0 || spacing > 32000) return 0;
    DrawGrid((int)slices, spacing / 1000.0f);
    return 1;
}
