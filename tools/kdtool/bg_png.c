#include "bg.h"
#include <errno.h>
#include <stdlib.h>

#define STBI_NO_LINEAR
#define STBI_ONLY_PNG
#define STBI_MAX_DIMENSIONS 8192
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"

#define STB_IMAGE_WRITE_STATIC
#define STBI_WRITE_NO_STDIO
#define STB_IMAGE_WRITE_IMPLEMENTATION
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "vendor/stb_image_write.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

uint8_t *bg_read_png(const char *path, int w, int h)
{
    FILE *f = bg_open(path, "rb");
    if (!f) return NULL;
    int x, y, channels;
    uint8_t *p = NULL;
    if (stbi_info_from_file(f, &x, &y, &channels) && x == w && y == h)
        p = stbi_load_from_file(f, &x, &y, &channels, 4);
    fclose(f);
    if (!p) errno = EINVAL;
    return p;
}

int bg_write_png(const char *path, int w, int h, const uint8_t *rgba)
{
    if (w < 1 || w > 8192 || h < 1 || h > 8192) return -1;
    int len;
    uint8_t *png = stbi_write_png_to_mem(rgba, w * 4, w, h, 4, &len);
    if (!png) return -1;
    FILE *f = bg_open(path, "wb");
    int ok = f && fwrite(png, 1, len, f) == (size_t)len;
    STBIW_FREE(png);
    if (f && fclose(f)) return -1;
    return ok ? 0 : -1;
}
