/* Simula apenas a interface de diretórios das ferramentas. Sem GPU e sem rede. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../recomp-ui/src/third_party/stb_image_write.h"

int main(int argc, char** argv) {
    if (argc > 1 && !strcmp(argv[1], "--no-launcher")) {
        const char* hd = getenv("PSX_FMV_HD_DIR");
        return !hd || strcmp(hd, "0");
    }
    const char *in = "", *out = "", *model = "", *n = "", *format = "";
    int scale = 0;
    for (int i = 1; i+1 < argc; i += 2) {
        switch (argv[i][1]) {
        case 'i': in = argv[i+1]; break;
        case 'o': out = argv[i+1]; break;
        case 'm': model = argv[i+1]; break;
        case 'n': n = argv[i+1]; break;
        case 's': scale = atoi(argv[i+1]); break;
        case 'f': format = argv[i+1]; break;
        }
    }
    int rife = !strcmp(model, "rife-v4.6");
    if (rife && getenv("FAIL_RIFE")) return 7;
    if (rife && strcmp(format, "%08d.png")) return 8;
    if (!rife && (strcmp(format, "png") || (scale != 4 && strcmp(n, "realesr-animevideov3")))) return 9;
    if (rife) {
        FILE* first = fopen("hd/000000.png", "rb");
        unsigned char header[20];
        if (!first || fread(header, 1, sizeof header, first) != sizeof header) return 12;
        fclose(first);
        scale = (header[18]*256 + header[19]) / 320;
    }
    int w = 320*scale, h = 240*scale;
    unsigned char* pixels = malloc(w*h*4);
    for (int i = 0; i < w*h; ++i) {
        int k = (i % 2) + 2*((i/w) % 2);
        unsigned char* p = pixels + 4*i;
        p[0] = 30 + k*30; p[1] = 60 + k*30; p[2] = 90 + k*30; p[3] = k == 3 ? 0 : 255;
    }
    int count = rife ? atoi(n) : 1000;
    for (int i = 0; i < count; ++i) {
        char name[256];
        if (!rife) {
            snprintf(name, sizeof name, "%s/%06d.png", in, i);
            FILE* f = fopen(name, "rb");
            if (!f && i) break;
            if (!f) return 10;
            fclose(f);
        }
        for (int k = 0; rife && k < w*h; ++k) pixels[4*k] = (unsigned char)(i * 7);
        snprintf(name, sizeof name, rife ? "%s/%08d.png" : "%s/%06d.png", out, i+rife);
        if (!stbi_write_png(name, w, h, 4, pixels, w*4)) return 11;
    }
    free(pixels);
    return 0;
}
