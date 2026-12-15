/* bg_pack.c - remonta os uploads P8 a partir das camadas da sala. */
#include "bg.h"

#include <errno.h>
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char name[64];
    uint8_t *pixels;
    int scale;
} Layer;

static int load_layer(Layer *layer, const BgTile *tile, const char *dir, const char *up, int n)
{
    char name[64], path[BG_PATH];
    bg_layer(name, tile);
    if (!strcmp(layer->name, name)) return 0;
    if (bg_join(path, up, name)) return -1;
    free(layer->pixels);
    layer->scale = n;
    layer->pixels = bg_read_png(path, 320*n, 240*n);
    if (!layer->pixels && errno == ENOENT) {
        if (bg_join(path, dir, name)) return -1;
        layer->scale = 1;
        layer->pixels = bg_read_png(path, 320, 240);
    }
    if (!layer->pixels) {
        fprintf(stderr, "falha ao ler %s (esperado %dx%d)\n", path,
                320*layer->scale, 240*layer->scale);
        return -1;
    }
    strcpy(layer->name, name);
    return 0;
}

static int outside(const BgTile *t)
{
    return t->x < 0 || t->x > 304 || t->y < 0 || t->y > 224;
}

static void copy_tile(uint8_t *atlas, const BgTile *t, const Layer *src, int n)
{
    int s = src->scale, step = n / s;
    for (int y = 0; y < 16*n; y++) {
        const uint8_t *row = src->pixels + 4*((t->y*s + y/step)*320*s + t->x*s);
        uint8_t *dst = atlas + 4*((t->v*n + y)*128*n + t->u*n);
        if (step == 1) memcpy(dst, row, 4*16*n);
        else for (int x = 0; x < 16*n; x++) memcpy(dst + 4*x, row + 4*(x/step), 4);
    }
}

static unsigned color_at(const uint8_t *page, const uint8_t *clut, int x, int y)
{
    const uint8_t *p = clut + 2*page[y*128 + x];
    return p[0] | (p[1] << 8);
}

/* Mantém a página nativa inclusive nas células sem ladrilho visível. */
static void native_rgb(uint8_t *atlas, const uint8_t *page, const uint8_t *clut, int n)
{
    for (int y = 0; y < 256*n; y++) {
        for (int x = 0; x < 128*n; x++, atlas += 4) {
            unsigned w = color_at(page, clut, x/n, y/n);
            for (int i = 0; i < 3; i++) atlas[i] = (((w >> (5*i)) & 31)*255 + 15)/31;
        }
    }
}

/* A máscara vem sempre do PS1. No modo STP8 preto opaco é descartado
 * pelo shader, mas preto com STP (0x8000) continua ocupado. */
static void fix_alpha(uint8_t *atlas, const uint8_t *page, const uint8_t *clut, int n, int st)
{
    for (int y = 0; y < 256*n; y++) {
        for (int x = 0; x < 128*n; x++, atlas += 4) {
            unsigned w = color_at(page, clut, x/n, y/n);
            if (!w) memset(atlas, 0, 4);
            else if (st && (w & 0x8000)) atlas[3] = 143;
            else {
                atlas[3] = 255;
                if (st && !(atlas[0] | atlas[1] | atlas[2])) atlas[0] = 1;
            }
        }
    }
}

/* Tags ou páginas distintas podem gerar o mesmo nome de arquivo. */
static unsigned first_hash(const uint64_t *hash, unsigned i)
{
    unsigned j = 0;
    while (hash[j] != hash[i]) j++;
    return j;
}

int bg_pack_view(const BgView *v, const char *dir, const char *up, const char *out, int n)
{
    unsigned modes[4][5] = {0}, palette[256] = {0};
    int skipped = 0;
    for (unsigned c = 0; c < v->cluts; c++)
        palette[v->tag[c]] = first_hash(v->palette_hash, c);
    for (unsigned i = 0; i < v->count; i++) {
        const BgTile *t = &v->tiles[i];
        modes[first_hash(v->page_hash, t->page)][palette[t->clut]] |= 1u << t->semi;
        skipped += outside(t);
    }

    Layer layer = {0};
    uint8_t *atlas = malloc(128*256*4*n*n);
    if (!atlas) return -1;
    for (unsigned p = 0; p < v->pages; p++) {
        for (unsigned c = 0; c < v->cluts; c++) {
            if (!modes[p][c]) continue;
            native_rgb(atlas, v->page[p], v->palette[c], n);
            /* Em caso de sobreposição vence o primeiro na ordem do MDT,
             * com prioridade para o fundo mesmo que apareça por último. */
            for (int bg = 0; bg <= 1; bg++) {
                for (unsigned i = v->count; i > 0; i--) {
                    const BgTile *t = &v->tiles[i-1];
                    if (v->page_hash[t->page] != v->page_hash[p] || palette[t->clut] != c ||
                        outside(t) || (t->depth == 8000 && !t->semi) != bg) continue;
                    if (load_layer(&layer, t, dir, up, n)) goto fail;
                    copy_tile(atlas, t, &layer, n);
                }
            }
            /* O loader recorta a página por draw e prefere a variante da primitiva. */
            for (int st = 0; st <= 1; st++) {
                if (!(modes[p][c] & (1u << st))) continue;
                char name[128], path[BG_PATH];
                snprintf(name, sizeof name, "texupload-%s-%016" PRIX64 "-%016" PRIX64
                         "-64x256-0-0-128x256-P0-255.png", st ? "STP8" : "P8",
                         v->page_hash[p], v->palette_hash[c]);
                fix_alpha(atlas, v->page[p], v->palette[c], n, st);
                if (bg_join(path, out, name) || bg_write_png(path, 128*n, 256*n, atlas)) goto fail;
            }
        }
    }
    free(layer.pixels);
    free(atlas);
    return skipped;
fail:
    free(layer.pixels);
    free(atlas);
    return -1;
}
