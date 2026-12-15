/* bg_extract.c - seção de imagem dos arquivos MDT de cenário. */
#include "bg.h"
#include "disc.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

extern int bg_disc_open(kd_disc *d, const char *path);

static unsigned u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static unsigned u32(const uint8_t *p)
{
    return u16(p) | u16(p + 2) << 16;
}

typedef struct {
    BgTile attr;
    unsigned first, count, palette;
} Group;

/* Cada avanço é limitado pelo fim da seção, inclusive nas animações
 * (que não precisamos interpretar para gerar as camadas). */
static int parse(const uint8_t *p, size_t size, BgView *v, Group **groups)
{
    const uint8_t *end = p + size;
    if (size < 12 || memcmp(p, "\1\0MK", 4) || u32(p + 4) != size - 12 ||
        u16(p + 10) != 0xabab) return -1;
    v->pages = p[8];
    v->cluts = p[9];
    if (!v->pages || v->pages > 4 || !v->cluts || v->cluts > 5) return -1;
    p += 12;

    for (unsigned i = 0; i < v->cluts; i++, p += 516) {
        if (end - p < 516 || memcmp(p, "KMC", 3)) return -1;
        v->tag[i] = p[3];
        for (unsigned j = 0; j < i; j++)
            if (v->tag[i] == v->tag[j]) return -1;
        memcpy(v->palette[i], p + 4, 512);
    }
    for (unsigned i = 0; i < v->pages; i++, p += 0x8010) {
        if (end - p < 0x8010 || u32(p) != 128 || u32(p + 4) != 256 ||
            p[8] != 8 || u32(p + 12) != 0x8000) return -1;
        memcpy(v->page[i], p + 16, 0x8000);
    }

    if (end - p < 0xb4 || u16(p + 4) != 320 || u16(p + 6) != 240) return -1;
    unsigned ng = u16(p + 0xb0), na = u16(p + 0xb2);
    p += 0xb4;
    for (unsigned i = 0; i < na; i++) {
        if (end - p < 8) return -1;
        unsigned bytes = 8 + 8 * u16(p + 2);
        if (end - p < bytes) return -1;
        p += bytes;
    }

    if (!ng || end - p < 16 * ng) return -1;
    *groups = calloc(ng, sizeof **groups);
    v->tiles = malloc((size_t)(end - p) / 8 * sizeof *v->tiles);
    if (!*groups || !v->tiles) return -1;

    for (unsigned i = 0; i < ng; i++) {
        if (end - p < 16) return -1;
        Group *g = *groups + i;
        g->first = v->count;
        g->count = u16(p + 12);
        g->attr = (BgTile){ .group = u32(p), .depth = u32(p + 4),
                            .clut = p[8], .blend = p[9], .semi = p[10] };
        while (g->palette < v->cluts && v->tag[g->palette] != g->attr.clut)
            g->palette++;
        if (g->palette == v->cluts || g->attr.semi > 1) return -1;
        p += 16;
        if (end - p < 8 * g->count || v->count + g->count > 1000000) return -1;
        for (unsigned j = 0; j < g->count; j++, p += 8) {
            if (p[0] >= v->pages || p[1] > 112 || p[2] > 240) return -1;
            BgTile *t = &v->tiles[v->count++];
            *t = g->attr;
            t->page = p[0];
            t->u = p[1];
            t->v = p[2];
            t->x = (int16_t)u16(p + 4);
            t->y = (int16_t)u16(p + 6);
        }
    }
    return p == end ? (int)ng : -1;
}

static void draw(uint8_t *rgba, const BgView *v, const Group *g)
{
    for (unsigned k = 0; k < g->count; k++) {
        const BgTile *t = &v->tiles[g->first + k];
        for (int j = 0; j < 16; j++) {
            int y = t->y + j;
            if (y < 0 || y >= 240) continue;
            for (int i = 0; i < 16; i++) {
                int x = t->x + i;
                if (x < 0 || x >= 320) continue;
                unsigned idx = v->page[t->page][(t->v + j) * 128 + t->u + i];
                unsigned word = u16(v->palette[g->palette] + 2 * idx);
                if (!word) continue;
                uint8_t *dst = rgba + 4 * (y * 320 + x);
                for (int c = 0; c < 3; c++)
                    dst[c] = (((word >> (5 * c)) & 31) * 255 + 15) / 31;
                dst[3] = 255;
            }
        }
    }
}

static int render(const char *dir, const BgView *v, const Group *groups, int n)
{
    const size_t bytes = 320 * 240 * 4;
    uint8_t *bg = calloc(2, bytes);
    if (!bg) return -1;
    uint8_t *layer = bg + bytes;
    char path[BG_PATH], name[64];
    int rc = -1;
    for (int i = 0; i < n; i++) {
        const Group *g = groups + i;
        if (g->attr.depth == 8000 && !g->attr.semi) {
            draw(bg, v, g);
            continue;
        }
        memset(layer, 0, bytes);
        draw(layer, v, g);
        bg_layer(name, &g->attr);
        if (bg_join(path, dir, name) || bg_write_png(path, 320, 240, layer)) goto done;
    }
    if (!bg_join(path, dir, "layer_bg.png")) rc = bg_write_png(path, 320, 240, bg);
done:
    free(bg);
    return rc;
}

static int extract_one(kd_disc *d, const kd_dirent *e, const char *dir)
{
    uint8_t header[0x4c];
    if (e->size < sizeof header || kd_disc_read(d, e->lba, sizeof header, header) ||
        memcmp(header, "mdt0", 4) || u32(header + 4) != e->size - 12 ||
        memcmp(header + 8, "\10ZZZ", 4) || u32(header + 12) != sizeof header) return -1;

    unsigned size = u32(header + 16);
    if (size > e->size - sizeof header || size > 16 * 1024 * 1024) return -1;
    uint8_t *data = malloc(sizeof header + size);
    BgView *v = calloc(1, sizeof *v);
    Group *groups = NULL;
    int rc = -1;
    if (data && v && !kd_disc_read(d, e->lba, sizeof header + size, data)) {
        int n = parse(data + sizeof header, size, v, &groups);
        if (n > 0 && !bg_mkdir(dir) && !render(dir, v, groups, n))
            rc = bg_save(dir, v);
    }
    free(groups);
    if (v) free(v->tiles);
    free(v);
    free(data);
    return rc;
}

static int walk(kd_disc *d, const kd_dirent *dir, const char *out, int depth)
{
    if (depth > 16) return -1;
    kd_dirent *list = NULL;
    int n = kd_iso_list(d, dir->lba, dir->size, &list);
    if (n < 0) return -1;
    int count = 0;
    for (int i = 0; i < n; i++) {
        kd_dirent *e = list + i;
        if (e->is_dir) {
            int sub = walk(d, e, out, depth + 1);
            if (sub < 0) { count = -1; break; }
            count += sub;
            continue;
        }
        char *name = e->name;
        name[strcspn(name, ";")] = '\0';
        char *ext = strrchr(name, '.');
        if (!ext || strlen(ext) != 4 || toupper((unsigned char)ext[1]) != 'M' ||
            toupper((unsigned char)ext[2]) != 'D' || toupper((unsigned char)ext[3]) != 'T')
            continue;
        *ext = '\0';
        char path[BG_PATH];
        if (!*name || strpbrk(name, "/\\:.") || bg_join(path, out, name) ||
            extract_one(d, e, path)) {
            fprintf(stderr, "falha ao extrair %s.MDT\n", name);
            count = -1;
            break;
        }
        count++;
    }
    free(list);
    return count;
}

int bg_extract(const char *disc, const char *out)
{
    kd_disc d;
    if (bg_disc_open(&d, disc)) return 1;
    kd_dirent mdt;
    int count = -1;
    if (!kd_iso_find(&d, "/MDT", &mdt) && mdt.is_dir && !bg_mkdir(out))
        count = walk(&d, &mdt, out, 0);
    kd_disc_close(&d);
    if (count <= 0) {
        fprintf(stderr, "falha na leitura de /MDT ou na escrita em %s\n", out);
        return 1;
    }
    printf("%d MDT extraidos\n", count);
    return 0;
}

