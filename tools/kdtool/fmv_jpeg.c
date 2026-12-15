#include "img_io.h"
#include <stdlib.h>
#include <string.h>

/* ---- Escritor JPEG baseline YCbCr 4:4:4 mínimo ---- */

static const uint8_t k_jpg_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

static const uint8_t k_std_y_qt[64] = {
    16, 11, 10, 16, 24, 40, 51, 61,
    12, 12, 14, 19, 26, 58, 60, 55,
    14, 13, 16, 24, 40, 57, 69, 56,
    14, 17, 22, 29, 51, 87, 80, 62,
    18, 22, 37, 56, 68,109,103, 77,
    24, 35, 55, 64, 81,104,113, 92,
    49, 64, 78, 87,103,121,120,101,
    72, 92, 95, 98,112,100,103, 99
};

static const uint8_t k_std_c_qt[64] = {
    17, 18, 24, 47, 99, 99, 99, 99,
    18, 21, 26, 66, 99, 99, 99, 99,
    24, 26, 56, 99, 99, 99, 99, 99,
    47, 66, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99,
    99, 99, 99, 99, 99, 99, 99, 99
};

static const uint8_t k_dc_y_bits[16] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0 };
static const uint8_t k_dc_y_vals[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };

static const uint8_t k_dc_c_bits[16] = { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0 };
static const uint8_t k_dc_c_vals[12] = { 0,1,2,3,4,5,6,7,8,9,10,11 };

static const uint8_t k_ac_y_bits[16] = { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,125 };
static const uint8_t k_ac_y_vals[162] = {
    0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,
    0x22,0x71,0x14,0x32,0x81,0x91,0xa1,0x08,0x23,0x42,0xb1,0xc1,0x15,0x52,0xd1,0xf0,
    0x24,0x33,0x62,0x72,0x82,0x09,0x0a,0x16,0x17,0x18,0x19,0x1a,0x25,0x26,0x27,0x28,
    0x29,0x2a,0x34,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,0x49,
    0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,0x69,
    0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
    0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,0xa6,0xa7,
    0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,0xc4,0xc5,
    0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,0xe1,0xe2,
    0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf1,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

static const uint8_t k_ac_c_bits[16] = { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,119 };
static const uint8_t k_ac_c_vals[162] = {
    0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,
    0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,0xa1,0xb1,0xc1,0x09,0x23,0x33,0x52,0xf0,
    0x15,0x62,0x72,0xd1,0x0a,0x16,0x24,0x34,0xe1,0x25,0xf1,0x17,0x18,0x19,0x1a,0x26,
    0x27,0x28,0x29,0x2a,0x35,0x36,0x37,0x38,0x39,0x3a,0x43,0x44,0x45,0x46,0x47,0x48,
    0x49,0x4a,0x53,0x54,0x55,0x56,0x57,0x58,0x59,0x5a,0x63,0x64,0x65,0x66,0x67,0x68,
    0x69,0x6a,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7a,0x82,0x83,0x84,0x85,0x86,0x87,
    0x88,0x89,0x8a,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9a,0xa2,0xa3,0xa4,0xa5,
    0xa6,0xa7,0xa8,0xa9,0xaa,0xb2,0xb3,0xb4,0xb5,0xb6,0xb7,0xb8,0xb9,0xba,0xc2,0xc3,
    0xc4,0xc5,0xc6,0xc7,0xc8,0xc9,0xca,0xd2,0xd3,0xd4,0xd5,0xd6,0xd7,0xd8,0xd9,0xda,
    0xe2,0xe3,0xe4,0xe5,0xe6,0xe7,0xe8,0xe9,0xea,0xf2,0xf3,0xf4,0xf5,0xf6,0xf7,0xf8,
    0xf9,0xfa
};

typedef struct {
    uint16_t code[256];
    uint8_t  len[256];
} jpg_huff;

static void build_huff(jpg_huff *h, const uint8_t bits[16], const uint8_t *vals)
{
    memset(h, 0, sizeof *h);
    int code = 0, idx = 0;
    for (int l = 1; l <= 16; l++) {
        for (int j = 0; j < bits[l - 1]; j++) {
            uint8_t sym = vals[idx++];
            h->code[sym] = (uint16_t)code;
            h->len[sym] = (uint8_t)l;
            code++;
        }
        code <<= 1;
    }
}

typedef struct {
    FILE    *fp;
    uint32_t acc;
    int      bits;
    int      err;
    uint8_t  buf[4096];
    size_t   bpos;
} jpg_bitw;

static void jw_flush_buf(jpg_bitw *w)
{
    if (w->bpos > 0) {
        if (!w->err && fwrite(w->buf, 1, w->bpos, w->fp) != w->bpos) w->err = 1;
        w->bpos = 0;
    }
}

static void jw_byte_raw(jpg_bitw *w, uint8_t b)
{
    if (w->bpos == sizeof w->buf) jw_flush_buf(w);
    w->buf[w->bpos++] = b;
}

static void jw_byte_stuffed(jpg_bitw *w, uint8_t b)
{
    jw_byte_raw(w, b);
    if (b == 0xFFu) jw_byte_raw(w, 0x00u);
}

static void jw_bits(jpg_bitw *w, uint32_t val, int n)
{
    w->acc = (w->acc << n) | (val & ((1u << n) - 1u));
    w->bits += n;
    while (w->bits >= 8) {
        w->bits -= 8;
        jw_byte_stuffed(w, (uint8_t)(w->acc >> w->bits));
    }
}

static void jw_flush_bits(jpg_bitw *w)
{
    if (w->bits > 0) {
        int pad = 8 - w->bits;
        jw_bits(w, (1u << pad) - 1u, pad);
    }
    jw_flush_buf(w);
}

static void jw_vli(jpg_bitw *w, const jpg_huff *dc_h, const jpg_huff *ac_h,
                   int *prev_dc, const float block[64], const uint8_t qt_zz[64],
                   const float dct_cos[8][8])
{
    float tmp[64], dct[64];
    for (int y = 0; y < 8; y++) {
        for (int u = 0; u < 8; u++) {
            float s = 0.0f;
            for (int x = 0; x < 8; x++) s += block[y * 8 + x] * dct_cos[u][x];
            tmp[y * 8 + u] = s;
        }
    }
    for (int v = 0; v < 8; v++) {
        for (int u = 0; u < 8; u++) {
            float s = 0.0f;
            for (int y = 0; y < 8; y++) s += tmp[y * 8 + u] * dct_cos[v][y];
            dct[v * 8 + u] = s;
        }
    }

    int q[64];
    for (int i = 0; i < 64; i++) {
        float val = dct[k_jpg_zigzag[i]] / (float)qt_zz[i];
        int iv = (int)(val >= 0.0f ? (val + 0.5f) : (val - 0.5f));
        if (iv < -1023) iv = -1023;
        if (iv > 1023) iv = 1023;
        q[i] = iv;
    }

    int diff = q[0] - *prev_dc;
    *prev_dc = q[0];
    if (diff == 0) {
        jw_bits(w, dc_h->code[0], dc_h->len[0]);
    } else {
        int a = diff < 0 ? -diff : diff;
        int nb = 0;
        while ((1 << nb) <= a) nb++;
        uint32_t bits = (uint32_t)(diff < 0 ? (diff - 1) : diff);
        jw_bits(w, dc_h->code[nb], dc_h->len[nb]);
        jw_bits(w, bits, nb);
    }

    int last_nz = 0;
    for (int i = 63; i > 0; i--) {
        if (q[i] != 0) { last_nz = i; break; }
    }
    int run = 0;
    for (int i = 1; i <= last_nz; i++) {
        int v = q[i];
        if (v == 0) {
            run++;
            continue;
        }
        while (run >= 16) {
            jw_bits(w, ac_h->code[0xF0], ac_h->len[0xF0]);
            run -= 16;
        }
        int a = v < 0 ? -v : v;
        int nb = 0;
        while ((1 << nb) <= a) nb++;
        uint8_t sym = (uint8_t)((run << 4) | nb);
        uint32_t bits = (uint32_t)(v < 0 ? (v - 1) : v);
        jw_bits(w, ac_h->code[sym], ac_h->len[sym]);
        jw_bits(w, bits, nb);
        run = 0;
    }
    if (last_nz < 63) {
        jw_bits(w, ac_h->code[0x00], ac_h->len[0x00]);
    }
}

static void write_dht(FILE *fp, uint8_t tc_th, const uint8_t bits[16],
                      const uint8_t *vals, uint16_t nvals)
{
    uint16_t len = (uint16_t)(2 + 1 + 16 + nvals);
    uint8_t hdr[5] = { 0xFF, 0xC4, (uint8_t)(len >> 8), (uint8_t)len, tc_th };
    fwrite(hdr, 1, 5, fp);
    fwrite(bits, 1, 16, fp);
    fwrite(vals, 1, nvals, fp);
}

int fmv_write_jpg_rgb(const char *utf8_path, int w, int h, const uint8_t *rgb, int quality)
{
    if (!utf8_path || w <= 0 || h <= 0 || w > 65535 || h > 65535 || !rgb) return -1;
    if (quality < 1) quality = 1;
    if (quality > 100) quality = 100;
    int sf = (quality < 50) ? (5000 / quality) : (200 - quality * 2);

    uint8_t y_qt[64], c_qt[64];
    for (int i = 0; i < 64; i++) {
        int zz = k_jpg_zigzag[i];
        int yv = (k_std_y_qt[zz] * sf + 50) / 100;
        int cv = (k_std_c_qt[zz] * sf + 50) / 100;
        y_qt[i] = (uint8_t)(yv < 1 ? 1 : (yv > 255 ? 255 : yv));
        c_qt[i] = (uint8_t)(cv < 1 ? 1 : (cv > 255 ? 255 : cv));
    }

    jpg_huff dc_y, dc_c, ac_y, ac_c;
    build_huff(&dc_y, k_dc_y_bits, k_dc_y_vals);
    build_huff(&dc_c, k_dc_c_bits, k_dc_c_vals);
    build_huff(&ac_y, k_ac_y_bits, k_ac_y_vals);
    build_huff(&ac_c, k_ac_c_bits, k_ac_c_vals);

    static const float dct_cos[8][8] = {
        { 0.353553391f,  0.353553391f,  0.353553391f,  0.353553391f,  0.353553391f,  0.353553391f,  0.353553391f,  0.353553391f },
        { 0.490392640f,  0.415734806f,  0.277785117f,  0.097545161f, -0.097545161f, -0.277785117f, -0.415734806f, -0.490392640f },
        { 0.461939766f,  0.191341716f, -0.191341716f, -0.461939766f, -0.461939766f, -0.191341716f,  0.191341716f,  0.461939766f },
        { 0.415734806f, -0.097545161f, -0.490392640f, -0.277785117f,  0.277785117f,  0.490392640f,  0.097545161f, -0.415734806f },
        { 0.353553391f, -0.353553391f, -0.353553391f,  0.353553391f,  0.353553391f, -0.353553391f, -0.353553391f,  0.353553391f },
        { 0.277785117f, -0.490392640f,  0.097545161f,  0.415734806f, -0.415734806f, -0.097545161f,  0.490392640f, -0.277785117f },
        { 0.191341716f, -0.461939766f,  0.461939766f, -0.191341716f, -0.191341716f,  0.461939766f, -0.461939766f,  0.191341716f },
        { 0.097545161f, -0.277785117f,  0.415734806f, -0.490392640f,  0.490392640f, -0.415734806f,  0.277785117f, -0.097545161f },
    };

    FILE *fp = fmv_fopen(utf8_path, "wb");
    if (!fp) return -1;

    static const uint8_t soi_app0[] = {
        0xFF,0xD8,
        0xFF,0xE0, 0x00,0x10, 'J','F','I','F',0, 1,1, 0, 0,1, 0,1, 0,0
    };
    fwrite(soi_app0, 1, sizeof soi_app0, fp);

    /* DQT */
    uint8_t dqt_hdr0[5] = { 0xFF, 0xDB, 0x00, 67, 0 };
    uint8_t dqt_hdr1[5] = { 0xFF, 0xDB, 0x00, 67, 1 };
    fwrite(dqt_hdr0, 1, 5, fp); fwrite(y_qt, 1, 64, fp);
    fwrite(dqt_hdr1, 1, 5, fp); fwrite(c_qt, 1, 64, fp);

    /* SOF0 (4:4:4) */
    uint8_t sof0[19] = {
        0xFF,0xC0, 0x00,17, 8,
        (uint8_t)(h >> 8), (uint8_t)h,
        (uint8_t)(w >> 8), (uint8_t)w,
        3,
        1, 0x11, 0,
        2, 0x11, 1,
        3, 0x11, 1
    };
    fwrite(sof0, 1, sizeof sof0, fp);

    /* DHT */
    write_dht(fp, 0x00, k_dc_y_bits, k_dc_y_vals, 12);
    write_dht(fp, 0x10, k_ac_y_bits, k_ac_y_vals, 162);
    write_dht(fp, 0x01, k_dc_c_bits, k_dc_c_vals, 12);
    write_dht(fp, 0x11, k_ac_c_bits, k_ac_c_vals, 162);

    /* SOS */
    static const uint8_t sos[] = {
        0xFF,0xDA, 0x00,12, 3,
        1,0x00, 2,0x11, 3,0x11,
        0, 63, 0
    };
    fwrite(sos, 1, sizeof sos, fp);

    jpg_bitw bw;
    memset(&bw, 0, sizeof bw);
    bw.fp = fp;

    int prev_y = 0, prev_cb = 0, prev_cr = 0;
    for (int by = 0; by < h; by += 8) {
        for (int bx = 0; bx < w; bx += 8) {
            float fy[64], fcb[64], fcr[64];
            for (int y = 0; y < 8; y++) {
                int sy = by + y;
                if (sy >= h) sy = h - 1;
                for (int x = 0; x < 8; x++) {
                    int sx = bx + x;
                    if (sx >= w) sx = w - 1;
                    const uint8_t *p = rgb + ((size_t)sy * (size_t)w + (size_t)sx) * 3u;
                    float r = (float)p[0], g = (float)p[1], b = (float)p[2];
                    int i = y * 8 + x;
                    fy[i]  =  0.29900f * r + 0.58700f * g + 0.11400f * b - 128.0f;
                    fcb[i] = -0.16874f * r - 0.33126f * g + 0.50000f * b;
                    fcr[i] =  0.50000f * r - 0.41869f * g - 0.08131f * b;
                }
            }
            jw_vli(&bw, &dc_y, &ac_y, &prev_y, fy, y_qt, dct_cos);
            jw_vli(&bw, &dc_c, &ac_c, &prev_cb, fcb, c_qt, dct_cos);
            jw_vli(&bw, &dc_c, &ac_c, &prev_cr, fcr, c_qt, dct_cos);
        }
    }
    jw_flush_bits(&bw);

    static const uint8_t eoi[2] = { 0xFF, 0xD9 };
    int ok = !bw.err && !ferror(fp) && fwrite(eoi, 1, 2, fp) == 2;
    int64_t size = fmv_ftell64(fp);
    if (size <= 0 || size > 64 * 1024 * 1024) ok = 0;
    if (fclose(fp) != 0) ok = 0;
    return ok ? 0 : -1;
}
