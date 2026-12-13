/* Verify visible pixels from the no-surface draw path, including padded rows
 * and a second frame. Run with sprite.vert.spv, sprite.frag.spv and ui-font.png. */
#include "offscreen.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int64_t rn_vk_window_close(void);
int64_t rn_vk_window_begin(int64_t);
int64_t rn_vk_window_enable_sprites(const char *, const char *);
int64_t rn_vk_window_texture(const char *);
int64_t rn_vk_window_rect(int64_t, int64_t, int64_t, int64_t, int64_t);
int64_t rn_vk_window_sprite_tinted(int64_t, int64_t, int64_t, int64_t, int64_t, int64_t);

enum { width = 320, height = 180, stride = width * 4 + 12 };
static unsigned char pixels[height][stride];

int main(void) {
    memset(pixels, 77, sizeof pixels);
    assert(!rn_vk_offscreen_open(0, height));
    assert(rn_vk_offscreen_open(width, height));
    assert(rn_vk_window_enable_sprites("sprite.vert.spv", "sprite.frag.spv"));
    const int64_t font = rn_vk_window_texture("ui-font.png");
    assert(font > 0);
    assert(rn_vk_window_begin(0x211f2b));
    assert(rn_vk_window_rect(159, 45, 2, 5, 0xff00ff));
    /* The top row of 'A' includes opaque white at (7, 16). */
    const int64_t area = ((INT64_C(1) * 4096 + 1) * 4096 + 16) * 4096 + 7;
    assert(rn_vk_window_sprite_tinted(font, 8, 12, 4 * 16384 + 4, area, 0x60ffffff));
    assert(rn_vk_offscreen_read(pixels, stride) == 1);
    assert(memcmp(&pixels[0][0], (unsigned char[]){33,31,43,255}, 4) == 0);
    assert(memcmp(&pixels[46][160*4], (unsigned char[]){255,0,255,255}, 4) == 0);
    assert(memcmp(&pixels[13][9*4], (unsigned char[]){96,255,255,255}, 4) == 0);
    assert(pixels[179][width*4] == 77);
    assert(rn_vk_window_begin(0x030507));
    assert(rn_vk_offscreen_read(pixels, stride) == 1);
    assert(memcmp(&pixels[13][9*4], (unsigned char[]){3,5,7,255}, 4) == 0);
    rn_vk_window_close();
    puts("Vulkan offscreen: RGBA rectangles and sprites verified without a surface");
}
