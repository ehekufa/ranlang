#include "pam.h"
#include "image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t side(const char *text) {
    uint32_t result = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return 0;
        result = result * 10 + (uint32_t)(*text - '0');
        if (result > rn_texture_max_side) return 0;
    }
    return result;
}

static char *line_text(FILE *f, char line[128]) {
    if (!fgets(line, 128, f)) return NULL;
    char *end = strchr(line, '\n');
    if (!end) return NULL;
    char *comment = strchr(line, '#');
    if (comment) end = comment;
    while (end > line && strchr(" \t\r", end[-1])) --end;
    *end = '\0';
    return line + strspn(line, " \t");
}

uint8_t *rn_pam_read_rgba(FILE *f, uint32_t *width, uint32_t *height) {
    uint8_t *pixels = NULL;
    uint32_t w = 0, h = 0, entries = 0;
    char line[128];
    const char *magic = line_text(f, line);
    if (!magic || strcmp(magic, "P7") != 0) return NULL;
    /* Bound header work as well as image dimensions. */
    for (unsigned i = 0; i < 64; ++i) {
        char *field = line_text(f, line);
        if (!field) break;
        if (!*field) continue;
        if (strcmp(field, "ENDHDR") == 0) {
            if (entries != 31) break;
            const size_t bytes = (size_t)w * h * 4;
            pixels = malloc(bytes);
            if (pixels && (fread(pixels, 1, bytes, f) != bytes || fgetc(f) != EOF || ferror(f))) {
                free(pixels);
                pixels = NULL;
            }
            break;
        }
        char *value = strpbrk(field, " \t");
        if (!value) break;
        *value++ = '\0';
        value += strspn(value, " \t");
        uint32_t bit;
        if (strcmp(field, "WIDTH") == 0 && (w = side(value))) bit = 1;
        else if (strcmp(field, "HEIGHT") == 0 && (h = side(value))) bit = 2;
        else if (strcmp(field, "DEPTH") == 0 && strcmp(value, "4") == 0) bit = 4;
        else if (strcmp(field, "MAXVAL") == 0 && strcmp(value, "255") == 0) bit = 8;
        else if (strcmp(field, "TUPLTYPE") == 0 && strcmp(value, "RGB_ALPHA") == 0) bit = 16;
        else break;
        if (entries & bit) break;
        entries |= bit;
    }
    if (pixels) { *width = w; *height = h; }
    return pixels;
}
