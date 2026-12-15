#pragma once
#include <stdint.h>
#include <stdio.h>

typedef struct {
    unsigned group, depth, page, u, v, clut, blend, semi;
    int x, y;
} BgTile;

typedef struct {
    unsigned pages, cluts, count;
    unsigned tag[5];
    uint8_t page[4][32768], palette[5][512];
    uint64_t page_hash[4], palette_hash[5];
    BgTile *tiles;
} BgView;

#define BG_PATH 4096
int bg_join(char *dst, const char *dir, const char *name);
int bg_mkdir(const char *dir);
FILE *bg_open(const char *path, const char *mode);
int bg_write_png(const char *path, int w, int h, const uint8_t *rgba);
uint8_t *bg_read_png(const char *path, int w, int h);
void bg_layer(char *name, const BgTile *tile);
int bg_save(const char *dir, BgView *view);
int bg_pack_view(const BgView *view, const char *dir, const char *up, const char *out, int scale);
int bg_extract(const char *disc, const char *out);
int bg_load(FILE *f, const char *dir, BgView *v);
