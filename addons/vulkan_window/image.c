#include "image.h"
#include "pam.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef RN_VK_ENABLE_PNG
#include <png.h>

/* Also bound the compressed input, including ancillary chunks. Use the
 * simplified API: libpng handles its error recovery and pixel transforms. */
static uint8_t *read_png(FILE *file, uint32_t *width, uint32_t *height) {
    enum { max_png_bytes = 32 * 1024 * 1024 };
    if (fseek(file, 0, SEEK_END) != 0) return NULL;
    const long size = ftell(file);
    if (size <= 0 || size > max_png_bytes || fseek(file, 0, SEEK_SET) != 0) return NULL;
    uint8_t *encoded = malloc((size_t)size);
    if (!encoded) return NULL;

    png_image image = {.version = PNG_IMAGE_VERSION};
    uint8_t *pixels = NULL;
    if (fread(encoded, 1, (size_t)size, file) != (size_t)size || fgetc(file) != EOF || ferror(file) ||
        !png_image_begin_read_from_memory(&image, encoded, (size_t)size)) goto done;
    if (!image.width || !image.height || image.width > rn_texture_max_side || image.height > rn_texture_max_side) goto done;
    image.format = PNG_FORMAT_RGBA;
    pixels = malloc((size_t)image.width * image.height * 4);
    if (pixels && !png_image_finish_read(&image, NULL, pixels, 0, NULL)) {
        free(pixels);
        pixels = NULL;
    }
    if (pixels) { *width = image.width; *height = image.height; }
done:
    png_image_free(&image);
    free(encoded);
    return pixels;
}
#endif

uint8_t *rn_texture_read_rgba(const char *path, uint32_t *width, uint32_t *height) {
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    uint8_t signature[8];
    const size_t got = fread(signature, 1, sizeof signature, file);
    uint8_t *pixels = NULL;
    uint32_t w, h;
    if (!ferror(file) && fseek(file, 0, SEEK_SET) == 0) {
#ifdef RN_VK_ENABLE_PNG
        if (got == sizeof signature && !png_sig_cmp(signature, 0, sizeof signature)) pixels = read_png(file, &w, &h);
        else
#endif
        if (got >= 2 && signature[0] == 'P' && signature[1] == '7') pixels = rn_pam_read_rgba(file, &w, &h);
    }
    if (fclose(file) != 0) { free(pixels); return NULL; }
    if (pixels) { *width = w; *height = h; }
    return pixels;
}
