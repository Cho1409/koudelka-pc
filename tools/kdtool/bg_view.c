/* O manifesto tem esquema e ordem fixos. native.bin guarda os uploads
 * originais para reconstruir a mascara e os blocos fora do quadro. */
#include "bg.h"
#include <inttypes.h>
#include <stdlib.h>
#include <string.h>
#define XXH_INLINE_ALL
#include "vendor/xxhash.h"

void bg_layer(char *name, const BgTile *t)
{
    if (t->depth == 8000 && !t->semi) strcpy(name, "layer_bg.png");
    else snprintf(name, 64, "layer_%u.png", t->group);
}

static int native(const char *dir, BgView *v, int save)
{
    char path[BG_PATH];
    if (bg_join(path, dir, "native.bin")) return -1;
    FILE *f = bg_open(path, save ? "wb" : "rb");
    if (!f) return -1;
    int ok = 1;
    for (unsigned i = 0; i < v->pages + v->cluts; i++) {
        int page = i < v->pages;
        unsigned j = page ? i : i - v->pages;
        uint8_t *data = page ? v->page[j] : v->palette[j];
        size_t size = page ? sizeof v->page[j] : sizeof v->palette[j];
        uint64_t *hash = page ? &v->page_hash[j] : &v->palette_hash[j];
        if (save) {
            *hash = XXH3_64bits(data, size);
            ok = fwrite(data, 1, size, f) == size;
        } else {
            ok = fread(data, 1, size, f) == size && *hash == XXH3_64bits(data, size);
        }
        if (!ok) break;
    }
    if (!save && fgetc(f) != EOF) ok = 0;
    return fclose(f) || !ok ? -1 : 0;
}

#define SIZES "\"source_words\":[64,256],\"texels\":[128,256],\"clut_words\":256,"
int bg_save(const char *dir, BgView *v)
{
    char path[BG_PATH];
    if (native(dir, v, 1) || bg_join(path, dir, "view.json")) return -1;
    FILE *f = bg_open(path, "wb");
    if (!f) return -1;
    fprintf(f, "{\n" SIZES "\n\"pages\":%u,\"cluts\":%u,\n\"tags\":[", v->pages, v->cluts);
    for (unsigned i = 0; i < v->cluts; i++) fprintf(f, "%s%u", i ? "," : "", v->tag[i]);
    fputs("],\n\"page_hashes\":[", f);
    for (unsigned i = 0; i < v->pages; i++)
        fprintf(f, "%s\"%016" PRIx64 "\"", i ? "," : "", v->page_hash[i]);
    fputs("],\n\"palette_hashes\":[", f);
    for (unsigned i = 0; i < v->cluts; i++)
        fprintf(f, "%s\"%016" PRIx64 "\"", i ? "," : "", v->palette_hash[i]);
    fprintf(f, "],\n\"count\":%u,\"tiles\":[\n", v->count);
    for (unsigned i = 0; i < v->count; i++) {
        const BgTile *t = v->tiles + i;
        fprintf(f, "%s{\"group\":%u,\"depth\":%u,\"page\":%u,\"u\":%u,\"v\":%u,"
                "\"x\":%d,\"y\":%d,\"clut\":%u,\"blend\":%u,\"semi\":%u}",
                i ? ",\n" : "", t->group, t->depth, t->page, t->u, t->v,
                t->x, t->y, t->clut, t->blend, t->semi);
    }
    fputs("\n]}\n", f);
    int error = ferror(f);
    return fclose(f) || error ? -1 : 0;
}

static int literal(FILE *f, const char *s)
{
    while (*s) if (fgetc(f) != *s++) return 0;
    return 1;
}

static int hashes(FILE *f, uint64_t *out, unsigned count)
{
    for (unsigned i = 0; i < count; i++) {
        if ((i && !literal(f, ",")) || !literal(f, "\"") ||
            fscanf(f, "%16" SCNx64, &out[i]) != 1 || !literal(f, "\"")) return 0;
    }
    return 1;
}

int bg_load(FILE *f, const char *dir, BgView *v)
{
    if (!literal(f, "{\n" SIZES "\n\"pages\":") ||
        fscanf(f, "%1u,\"cluts\":%1u", &v->pages, &v->cluts) != 2 ||
        !v->pages || v->pages > 4 || !v->cluts || v->cluts > 5 ||
        !literal(f, ",\n\"tags\":[")) return -1;
    for (unsigned i = 0; i < v->cluts; i++) {
        if ((i && !literal(f, ",")) || fscanf(f, "%3u", &v->tag[i]) != 1 ||
            v->tag[i] > 255) return -1;
        for (unsigned j = 0; j < i; j++) if (v->tag[i] == v->tag[j]) return -1;
    }
    if (!literal(f, "],\n\"page_hashes\":[") || !hashes(f, v->page_hash, v->pages) ||
        !literal(f, "],\n\"palette_hashes\":[") || !hashes(f, v->palette_hash, v->cluts) ||
        !literal(f, "],\n\"count\":") || fscanf(f, "%7u", &v->count) != 1 ||
        v->count > 1000000 || !literal(f, ",\"tiles\":[\n")) return -1;
    v->tiles = calloc(v->count + 1, sizeof *v->tiles);
    if (!v->tiles) return -1;
    for (unsigned i = 0; i < v->count; i++) {
        BgTile *t = v->tiles + i;
        unsigned long long group, depth;
        if ((i && !literal(f, ",\n")) ||
            fscanf(f, "{\"group\":%10llu,\"depth\":%10llu,\"page\":%1u,\"u\":%3u,\"v\":%3u,"
                   "\"x\":%6d,\"y\":%6d,\"clut\":%3u,\"blend\":%3u,\"semi\":%1u",
                   &group, &depth, &t->page, &t->u, &t->v, &t->x, &t->y,
                   &t->clut, &t->blend, &t->semi) != 10 || !literal(f, "}") ||
            group > UINT32_MAX || depth > UINT32_MAX || t->page >= v->pages ||
            t->u > 112 || t->v > 240 || t->semi > 1 || t->blend > 255 ||
            t->x < -32768 || t->x > 32767 || t->y < -32768 || t->y > 32767) return -1;
        t->group = (unsigned)group;
        t->depth = (unsigned)depth;
        unsigned j = 0;
        while (j < v->cluts && v->tag[j] != t->clut) j++;
        if (j == v->cluts) return -1;
    }
    if (!literal(f, "\n]}\n") || fgetc(f) != EOF) return -1;
    return native(dir, v, 0);
}
