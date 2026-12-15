/*
 * mdec_v2.c - decodificador do bitstream STR v2 (MDEC PS1, 24-bit RGB).
 *
 * Segue a especificação psx-spx "MDEC / STR" e o pipeline de dequantização,
 * IDCT e conversão YCbCr->RGB do runtime (psxrecomp/runtime/src/mdec.c).
 */
#include "mdec_v2.h"

#include <stdlib.h>
#include <string.h>

static uint16_t le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static int16_t sign_extend_10(uint32_t value)
{
    return (int16_t)((int16_t)(value << 6) >> 6);
}

static int sign_x_to_s32(int bits, int v)
{
    int shift = 32 - bits;
    return (int)(((int32_t)((uint32_t)v << shift)) >> shift);
}

static int clamp_int(int value, int lo, int hi)
{
    if (value < lo) return lo;
    if (value > hi) return hi;
    return value;
}

static int mask9_clamp_s8(int v)
{
    v = sign_x_to_s32(9, v);
    if (v < -128) v = -128;
    if (v >  127) v =  127;
    return v;
}

/* Tabela zig-zag em ordem coluna-maior pareada com s_scale transposta (idêntica a mdec.c). */
static const uint8_t k_zigzag_to_linear[64] = {
    0x00, 0x08, 0x01, 0x02, 0x09, 0x10, 0x18, 0x11,
    0x0a, 0x03, 0x04, 0x0b, 0x12, 0x19, 0x20, 0x28,
    0x21, 0x1a, 0x13, 0x0c, 0x05, 0x06, 0x0d, 0x14,
    0x1b, 0x22, 0x29, 0x30, 0x38, 0x31, 0x2a, 0x23,
    0x1c, 0x15, 0x0e, 0x07, 0x0f, 0x16, 0x1d, 0x24,
    0x2b, 0x32, 0x39, 0x3a, 0x33, 0x2c, 0x25, 0x1e,
    0x17, 0x1f, 0x26, 0x2d, 0x34, 0x3b, 0x3c, 0x35,
    0x2e, 0x27, 0x2f, 0x36, 0x3d, 0x3e, 0x37, 0x3f
};

/* Tabela padrão de quantização PS1 (Y e UV idênticas em STR v2). */
static const uint8_t k_psx_quant[64] = {
     2, 16, 16, 19, 16, 19, 22, 22,
    22, 22, 22, 22, 26, 24, 26, 27,
    27, 27, 26, 26, 26, 26, 27, 27,
    27, 29, 29, 29, 34, 34, 34, 29,
    29, 29, 27, 27, 29, 29, 32, 32,
    34, 34, 37, 38, 37, 35, 35, 34,
    35, 38, 38, 40, 40, 40, 48, 48,
    46, 46, 56, 56, 58, 69, 69, 83
};

/* Matriz IDCT padrão do PS1 (antes da transposição e >>3). */
static const int16_t k_psx_scale_raw[64] = {
    23170,  23170,  23170,  23170,  23170,  23170,  23170,  23170,
    32138,  27245,  18204,   6392,  -6393, -18205, -27246, -32139,
    30273,  12539, -12540, -30274, -30274, -12540,  12539,  30273,
    27245,  -6393, -32139, -18205,  18204,  32138,   6392, -27246,
    23170, -23171, -23171,  23170,  23170, -23171, -23171,  23170,
    18204, -32139,   6392,  27245, -27246,  -6393,  32138, -18205,
    12539, -30274,  30273, -12540, -12540,  30273, -30274,  12539,
     6392, -18205,  27245, -32139,  32138, -27246,  18204,  -6393
};

static int16_t s_scale[64];
static int     s_tables_init = 0;

/* Trie binária para VLC AC (MPEG-1 B.14 / PS1 STR v2). */
typedef struct {
    int16_t child[2];
    int16_t sym; /* -1 interno, -2 EOB, -3 ESC, >=0 (run<<8)|level */
} vlc_node;

#define VLC_MAX_NODES 512
static vlc_node s_trie[VLC_MAX_NODES];
static int      s_trie_len = 0;

typedef struct {
    const char *bits;
    int         run;
    int         level; /* -2 EOB, -3 ESC, >0 level */
} vlc_def;

static const vlc_def k_vlc_defs[] = {
    { "10", -1, -2 }, /* EOB */
    { "000001", -1, -3 }, /* ESC */
    { "11", 0, 1 },
    { "011", 1, 1 },
    { "0100", 0, 2 }, { "0101", 2, 1 },
    { "00101", 0, 3 }, { "00111", 3, 1 }, { "00110", 4, 1 },
    { "000110", 1, 2 }, { "000111", 5, 1 }, { "000101", 6, 1 }, { "000100", 7, 1 },
    { "0000110", 0, 4 }, { "0000100", 2, 2 }, { "0000111", 8, 1 }, { "0000101", 9, 1 },
    { "00100110", 0, 5 }, { "00100001", 0, 6 }, { "00100101", 1, 3 }, { "00100100", 3, 2 },
    { "00100111", 10, 1 }, { "00100011", 11, 1 }, { "00100010", 12, 1 }, { "00100000", 13, 1 },
    { "0000001010", 0, 7 }, { "0000001100", 1, 4 }, { "0000001011", 2, 3 }, { "0000001111", 4, 2 },
    { "0000001001", 5, 2 }, { "0000001110", 14, 1 }, { "0000001101", 15, 1 }, { "0000001000", 16, 1 },
    { "000000011101", 0, 8 }, { "000000011000", 0, 9 }, { "000000010011", 0, 10 }, { "000000010000", 0, 11 },
    { "000000011011", 1, 5 }, { "000000010100", 2, 4 }, { "000000011100", 3, 3 }, { "000000010010", 4, 3 },
    { "000000011110", 6, 2 }, { "000000010101", 7, 2 }, { "000000011111", 17, 1 }, { "000000011010", 18, 1 },
    { "000000011001", 19, 1 }, { "000000010111", 20, 1 }, { "000000010110", 21, 1 }, { "000000010001", 8, 2 },
    { "0000000011010", 0, 12 }, { "0000000011001", 0, 13 }, { "0000000011000", 0, 14 }, { "0000000010111", 0, 15 },
    { "0000000010110", 1, 6 }, { "0000000010101", 1, 7 }, { "0000000010100", 2, 5 }, { "0000000010011", 3, 4 },
    { "0000000010010", 5, 3 }, { "0000000010001", 9, 2 }, { "0000000010000", 10, 2 }, { "0000000011111", 22, 1 },
    { "0000000011110", 23, 1 }, { "0000000011101", 24, 1 }, { "0000000011100", 25, 1 }, { "0000000011011", 26, 1 },
    { "00000000011111", 0, 16 }, { "00000000011110", 0, 17 }, { "00000000011101", 0, 18 }, { "00000000011100", 0, 19 },
    { "00000000011011", 0, 20 }, { "00000000011010", 0, 21 }, { "00000000011001", 0, 22 }, { "00000000011000", 0, 23 },
    { "00000000010111", 0, 24 }, { "00000000010110", 0, 25 }, { "00000000010101", 0, 26 }, { "00000000010100", 0, 27 },
    { "00000000010011", 0, 28 }, { "00000000010010", 0, 29 }, { "00000000010001", 0, 30 }, { "00000000010000", 0, 31 },
    { "000000000011111", 1, 8 }, { "000000000011110", 1, 9 }, { "000000000011101", 1, 10 }, { "000000000011100", 1, 11 },
    { "000000000011011", 1, 12 }, { "000000000011010", 1, 13 }, { "000000000011001", 1, 14 }, { "000000000011000", 0, 32 },
    { "000000000010111", 0, 33 }, { "000000000010110", 0, 34 }, { "000000000010101", 0, 35 }, { "000000000010100", 0, 36 },
    { "000000000010011", 0, 37 }, { "000000000010010", 0, 38 }, { "000000000010001", 0, 39 }, { "000000000010000", 0, 40 },
    { "0000000000011111", 27, 1 }, { "0000000000011110", 28, 1 }, { "0000000000011101", 29, 1 }, { "0000000000011100", 30, 1 },
    { "0000000000011011", 31, 1 }, { "0000000000011010", 11, 2 }, { "0000000000011001", 12, 2 }, { "0000000000011000", 13, 2 },
    { "0000000000010111", 14, 2 }, { "0000000000010110", 15, 2 }, { "0000000000010101", 16, 2 }, { "0000000000010100", 6, 3 },
    { "0000000000010011", 1, 15 }, { "0000000000010010", 1, 16 }, { "0000000000010001", 1, 17 }, { "0000000000010000", 1, 18 }
};

static int new_trie_node(void)
{
    if (s_trie_len >= VLC_MAX_NODES) abort();
    int id = s_trie_len++;
    s_trie[id].child[0] = -1;
    s_trie[id].child[1] = -1;
    s_trie[id].sym = -1;
    return id;
}

static void init_tables(void)
{
    if (s_tables_init) return;
    for (uint32_t i = 0; i < 64u; i++) {
        uint32_t t = ((i & 7u) << 3) | ((i >> 3) & 7u);
        s_scale[t] = (int16_t)(k_psx_scale_raw[i] >> 3);
    }
    s_trie_len = 0;
    new_trie_node(); /* raiz = 0 */
    size_t n = sizeof k_vlc_defs / sizeof k_vlc_defs[0];
    for (size_t i = 0; i < n; i++) {
        int cur = 0;
        for (const char *p = k_vlc_defs[i].bits; *p; p++) {
            int b = (*p == '1') ? 1 : 0;
            if (s_trie[cur].child[b] < 0) {
                s_trie[cur].child[b] = (int16_t)new_trie_node();
            }
            cur = s_trie[cur].child[b];
        }
        if (k_vlc_defs[i].level < 0) {
            s_trie[cur].sym = (int16_t)k_vlc_defs[i].level;
        } else {
            s_trie[cur].sym = (int16_t)((k_vlc_defs[i].run << 8) | k_vlc_defs[i].level);
        }
    }
    s_tables_init = 1;
}

typedef struct {
    const uint8_t *data;
    uint32_t       nwords;
    uint32_t       pos;
    uint32_t       total_bits;
} bit_reader;

static int br_read_bit(bit_reader *br)
{
    if (br->pos >= br->total_bits) return -1;
    uint32_t wi = br->pos >> 4;
    uint16_t w = le16(br->data + wi * 2u);
    int b = (w >> (15u - (br->pos & 15u))) & 1;
    br->pos++;
    return b;
}

static int br_read_bits(bit_reader *br, int n, uint32_t *out)
{
    uint32_t v = 0;
    for (int i = 0; i < n; i++) {
        int b = br_read_bit(br);
        if (b < 0) return -1;
        v = (v << 1) | (uint32_t)b;
    }
    *out = v;
    return 0;
}

static void idct_block_dc_only(int16_t *block)
{
    int16_t tmp0[8];
    int dc = block[0];
    for (int x = 0; x < 8; x++) {
        int sum = dc * (int)s_scale[x * 8];
        tmp0[x] = (int16_t)((sum + 0x4000) >> 15);
    }
    for (int col = 0; col < 8; col++) {
        for (int x = 0; x < 8; x++) {
            int sum = (int)tmp0[col] * (int)s_scale[x * 8];
            block[col * 8 + x] = (int16_t)mask9_clamp_s8((sum + 0x4000) >> 15);
        }
    }
}

static void idct_block(int16_t *block)
{
    int ac = 0;
    int16_t tmp[64];
    for (int i = 1; i < 64; i++) ac |= block[i];
    if (!ac) {
        idct_block_dc_only(block);
        return;
    }

    for (int col = 0; col < 8; col++) {
        const int16_t *src = block + col * 8;
        int col_or = (int)src[0] | (int)src[1] | (int)src[2] | (int)src[3] |
                     (int)src[4] | (int)src[5] | (int)src[6] | (int)src[7];
        if (!col_or) {
            for (int x = 0; x < 8; x++) tmp[x * 8 + col] = 0;
            continue;
        }
        for (int x = 0; x < 8; x++) {
            int sum = 0;
            const int16_t *sc = s_scale + x * 8;
            for (int u = 0; u < 8; u++) sum += (int)src[u] * (int)sc[u];
            tmp[x * 8 + col] = (int16_t)((sum + 0x4000) >> 15);
        }
    }
    for (int col = 0; col < 8; col++) {
        const int16_t *src = tmp + col * 8;
        int col_or = (int)src[0] | (int)src[1] | (int)src[2] | (int)src[3] |
                     (int)src[4] | (int)src[5] | (int)src[6] | (int)src[7];
        if (!col_or) {
            for (int x = 0; x < 8; x++) block[col * 8 + x] = 0;
            continue;
        }
        for (int x = 0; x < 8; x++) {
            int sum = 0;
            const int16_t *sc = s_scale + x * 8;
            for (int u = 0; u < 8; u++) sum += (int)src[u] * (int)sc[u];
            block[col * 8 + x] = (int16_t)mask9_clamp_s8((sum + 0x4000) >> 15);
        }
    }
}

static int decode_v2_block(bit_reader *br, uint16_t qscale, int16_t block[64],
                           mdec_stats *stats)
{
    memset(block, 0, 64 * sizeof(int16_t));
    uint32_t dc_bits = 0;
    if (br_read_bits(br, 10, &dc_bits) != 0) return -1;

    int ci = sign_extend_10(dc_bits);
    int q = (int)k_psx_quant[0];
    int tmp = (ci * q * 16) + (ci ? (ci < 0 ? 8 : -8) : 0);
    block[0] = (int16_t)clamp_int(tmp, -0x4000, 0x3FFF);

    uint32_t k = 0;
    for (;;) {
        int node = 0;
        while (s_trie[node].sym == -1) {
            int b = br_read_bit(br);
            if (b < 0) return -1;
            node = s_trie[node].child[b];
            if (node < 0) return -1;
        }
        int sym = s_trie[node].sym;
        if (sym == -2) break; /* EOB ("10") */

        uint32_t run = 0;
        if (sym == -3) {
            uint32_t rbits = 0, lbits = 0;
            if (br_read_bits(br, 6, &rbits) != 0) return -1;
            if (br_read_bits(br, 10, &lbits) != 0) return -1;
            run = rbits;
            ci = sign_extend_10(lbits);
        } else {
            int sbit = br_read_bit(br);
            if (sbit < 0) return -1;
            run = (uint32_t)(sym >> 8);
            int mag = sym & 0xFF;
            ci = sbit ? -mag : mag;
        }

        k += run + 1u;
        if (k >= 64u) {
            if (stats) stats->k_overflows++;
            return -1;
        }
        q = (int)qscale * (int)k_psx_quant[k];
        tmp = (q != 0) ? ((((ci * q) >> 3) * 16) + (ci ? (ci < 0 ? 8 : -8) : 0))
                       : (ci * 32);
        block[k_zigzag_to_linear[k]] = (int16_t)clamp_int(tmp, -0x4000, 0x3FFF);
    }

    idct_block(block);
    return 0;
}

/* ---- Pós-processamento opcional (só para os pacotes HD) -------------------
 *
 * O MDEC quantiza cada bloco 8x8 sozinho, então a borda entre blocos vira um
 * degrau visível em áreas lisas, e o Real-ESRGAN amplia esse degrau. O filtro
 * abaixo segue a ideia do deblocking do H.264: só mexe na borda quando a
 * diferença é pequena (degrau de quantização) e deixa as bordas reais em paz.
 * Os limites crescem com o qscale do quadro, que mede a força da compressão.
 * A cor (Cb/Cr) tem metade da resolução; em vez de duplicar cada amostra,
 * interpolamos com as amostras centradas entre dois pixels, como no MPEG-1. */

static int iabs(int v) { return v < 0 ? -v : v; }

typedef struct deblock_params {
    int alpha; /* diferença máxima através da borda */
    int beta;  /* variação máxima dentro de cada lado */
    int tc;    /* correção máxima no filtro fraco */
} deblock_params;

static deblock_params deblock_for(int qscale, int strength)
{
    /* strength: 1 leve, 2 médio, 3 forte (multiplicador em quartos). */
    static const int mul[4] = {0, 4, 6, 9};
    int m = mul[clamp_int(strength, 0, 3)];
    int q = clamp_int(qscale, 1, 63);
    deblock_params p;
    p.alpha = ((6 + 3 * q) * m) / 4;
    p.beta  = ((2 + q) * m) / 4;
    p.tc    = ((2 + q) * m) / 8;
    if (p.tc < 1) p.tc = 1;
    return p;
}

static void deblock_edge_luma(int16_t *q, ptrdiff_t s, const deblock_params *dp)
{
    int p3 = q[-4 * s], p2 = q[-3 * s], p1 = q[-2 * s], p0 = q[-s];
    int q0 = q[0], q1 = q[s], q2 = q[2 * s], q3 = q[3 * s];
    if (iabs(p0 - q0) >= dp->alpha || iabs(p1 - p0) >= dp->beta || iabs(q1 - q0) >= dp->beta)
        return;
    int ap = iabs(p2 - p0), aq = iabs(q2 - q0);
    if (ap < dp->beta && aq < dp->beta && iabs(p0 - q0) < (dp->alpha >> 2) + 2) {
        /* Área lisa dos dois lados: suaviza três pixels de cada lado. */
        q[-s]     = (int16_t)((p2 + 2 * p1 + 2 * p0 + 2 * q0 + q1 + 4) >> 3);
        q[-2 * s] = (int16_t)((p2 + p1 + p0 + q0 + 2) >> 2);
        q[-3 * s] = (int16_t)((2 * p3 + 3 * p2 + p1 + p0 + q0 + 4) >> 3);
        q[0]      = (int16_t)((p1 + 2 * p0 + 2 * q0 + 2 * q1 + q2 + 4) >> 3);
        q[s]      = (int16_t)((p0 + q0 + q1 + q2 + 2) >> 2);
        q[2 * s]  = (int16_t)((2 * q3 + 3 * q2 + q1 + q0 + p0 + 4) >> 3);
        return;
    }
    int tc = dp->tc + (ap < dp->beta) + (aq < dp->beta);
    int d = clamp_int((4 * (q0 - p0) + (p1 - q1) + 4) >> 3, -tc, tc);
    q[-s] = (int16_t)clamp_int(p0 + d, -128, 127);
    q[0]  = (int16_t)clamp_int(q0 - d, -128, 127);
    if (ap < dp->beta)
        q[-2 * s] = (int16_t)(p1 + clamp_int((p2 + ((p0 + q0 + 1) >> 1) - 2 * p1) >> 1, -dp->tc, dp->tc));
    if (aq < dp->beta)
        q[s] = (int16_t)(q1 + clamp_int((q2 + ((p0 + q0 + 1) >> 1) - 2 * q1) >> 1, -dp->tc, dp->tc));
}

static void deblock_edge_chroma(int16_t *q, ptrdiff_t s, const deblock_params *dp)
{
    int p1 = q[-2 * s], p0 = q[-s], q0 = q[0], q1 = q[s];
    if (iabs(p0 - q0) >= dp->alpha || iabs(p1 - p0) >= dp->beta || iabs(q1 - q0) >= dp->beta)
        return;
    if (iabs(p0 - q0) < (dp->alpha >> 2) + 2) {
        q[-s] = (int16_t)((2 * p1 + p0 + q1 + 2) >> 2);
        q[0]  = (int16_t)((2 * q1 + q0 + p1 + 2) >> 2);
        return;
    }
    int d = clamp_int((4 * (q0 - p0) + (p1 - q1) + 4) >> 3, -dp->tc, dp->tc);
    q[-s] = (int16_t)clamp_int(p0 + d, -128, 127);
    q[0]  = (int16_t)clamp_int(q0 - d, -128, 127);
}

static void deblock_plane(int16_t *pl, int w, int h, int luma, const deblock_params *dp)
{
    /* Bordas verticais (filtra na horizontal), depois as horizontais. */
    for (int y = 0; y < h; y++)
        for (int x = 8; x < w; x += 8) {
            int16_t *q = pl + (size_t)y * (size_t)w + (size_t)x;
            if (luma) deblock_edge_luma(q, 1, dp); else deblock_edge_chroma(q, 1, dp);
        }
    for (int y = 8; y < h; y += 8)
        for (int x = 0; x < w; x++) {
            int16_t *q = pl + (size_t)y * (size_t)w + (size_t)x;
            if (luma) deblock_edge_luma(q, w, dp); else deblock_edge_chroma(q, w, dp);
        }
}

/* Amostra de cor para o pixel de luma (x, y), em dezesseis avos: a amostra c
 * fica no centro dos pixels 2c e 2c+1, então o pixel x está em x/2 - 1/4. */
static int chroma_at(const int16_t *pl, int cw, int ch, int x, int y)
{
    int x0 = (x - 1) >> 1, y0 = (y - 1) >> 1;
    int fx = (x & 1) ? 1 : 3, fy = (y & 1) ? 1 : 3; /* peso da amostra seguinte, em quartos */
    int x1 = x0 + 1, y1 = y0 + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= cw) x1 = cw - 1;
    if (y1 >= ch) y1 = ch - 1;
    int a = pl[y0 * cw + x0], b = pl[y0 * cw + x1];
    int c = pl[y1 * cw + x0], d = pl[y1 * cw + x1];
    return (a * (4 - fx) + b * fx) * (4 - fy) + (c * (4 - fx) + d * fx) * fy;
}

static int round16(int v) { return v >= 0 ? (v + 8) >> 4 : -((-v + 8) >> 4); }

int mdec_decode_v2(const uint8_t *frame_data, size_t frame_size,
                      int width, int height, uint8_t *rgb_out,
                      mdec_stats *stats)
{
    return mdec_decode_v2_ex(frame_data, frame_size, width, height, rgb_out, stats, NULL);
}

int mdec_decode_v2_ex(const uint8_t *frame_data, size_t frame_size,
                      int width, int height, uint8_t *rgb_out,
                      mdec_stats *stats, const mdec_post *post)
{
    init_tables();
    if (stats) memset(stats, 0, sizeof *stats);
    if (!frame_data || frame_size < 10u || !rgb_out) return -1;
    if (width <= 0 || height <= 0 || (width % 16) != 0 || (height % 16) != 0) return -1;

    uint16_t bs_magic = le16(frame_data + 2);
    uint16_t qscale   = le16(frame_data + 4);
    uint16_t version  = le16(frame_data + 6);
    if (bs_magic != 0x3800u || version != 2u || qscale > 63 || (frame_size & 1)) return -1;

    size_t payload_bytes = (frame_size - 8u) & ~(size_t)1u;
    bit_reader br;
    br.data = frame_data + 8u;
    br.nwords = (uint32_t)(payload_bytes / 2u);
    br.pos = 0;
    br.total_bits = br.nwords * 16u;

    int mb_w = width / 16;
    int mb_h = height / 16;
    int cw = width / 2, ch = height / 2;
    uint32_t total_mb = (uint32_t)(mb_w * mb_h);
    uint32_t decoded_mb = 0;
    int rc = -1;

    /* Planos inteiros: Y em resolução cheia, Cb/Cr em meia resolução. */
    int16_t *ypl = (int16_t *)malloc((size_t)width * (size_t)height * sizeof(int16_t));
    int16_t *cbpl = (int16_t *)malloc((size_t)cw * (size_t)ch * sizeof(int16_t));
    int16_t *crpl = (int16_t *)malloc((size_t)cw * (size_t)ch * sizeof(int16_t));
    if (!ypl || !cbpl || !crpl) goto done;

    for (int mb_x = 0; mb_x < mb_w; mb_x++) {
        for (int mb_y = 0; mb_y < mb_h; mb_y++) {
            int16_t crblk[64], cbblk[64], yblk[4][64];
            if (decode_v2_block(&br, qscale, crblk, stats) != 0 ||
                decode_v2_block(&br, qscale, cbblk, stats) != 0 ||
                decode_v2_block(&br, qscale, yblk[0], stats) != 0 ||
                decode_v2_block(&br, qscale, yblk[1], stats) != 0 ||
                decode_v2_block(&br, qscale, yblk[2], stats) != 0 ||
                decode_v2_block(&br, qscale, yblk[3], stats) != 0) {
                goto done;
            }
            decoded_mb++;
            for (int py = 0; py < 16; py++)
                for (int px = 0; px < 16; px++) {
                    int y_idx = (py >= 8 ? 2 : 0) + (px >= 8 ? 1 : 0);
                    ypl[(size_t)(mb_y * 16 + py) * (size_t)width + (size_t)(mb_x * 16 + px)] =
                        yblk[y_idx][(px & 7) + (py & 7) * 8];
                }
            for (int py = 0; py < 8; py++)
                for (int px = 0; px < 8; px++) {
                    size_t o = (size_t)(mb_y * 8 + py) * (size_t)cw + (size_t)(mb_x * 8 + px);
                    cbpl[o] = cbblk[px + py * 8];
                    crpl[o] = crblk[px + py * 8];
                }
        }
    }
    if (decoded_mb != total_mb) goto done;
    if (br.pos > br.total_bits || (br.total_bits - br.pos) > 64u) goto done;

    int clean = post && (post->deblock > 0 || post->smooth_chroma);
    if (post && post->deblock > 0) {
        deblock_params dp = deblock_for(qscale, post->deblock);
        deblock_plane(ypl, width, height, 1, &dp);
        deblock_plane(cbpl, cw, ch, 0, &dp);
        deblock_plane(crpl, cw, ch, 0, &dp);
    }
    int smooth = post && post->smooth_chroma;

    for (int y = 0; y < height; y++) {
        uint8_t *dst = rgb_out + (size_t)y * (size_t)width * 3u;
        for (int x = 0; x < width; x++) {
            int y_val = ypl[(size_t)y * (size_t)width + (size_t)x];
            int cb, cr;
            if (smooth) {
                cb = round16(chroma_at(cbpl, cw, ch, x, y));
                cr = round16(chroma_at(crpl, cw, ch, x, y));
            } else {
                size_t o = (size_t)(y >> 1) * (size_t)cw + (size_t)(x >> 1);
                cb = cbpl[o];
                cr = crpl[o];
            }
            int r = y_val + (((359 * cr) + 0x80) >> 8);
            int g = y_val + ((((-88 * cb) & ~0x1F) + ((-183 * cr) & ~0x07) + 0x80) >> 8);
            int b = y_val + (((454 * cb) + 0x80) >> 8);
            if (clean) {
                /* Satura em vez de dar a volta em 9 bits como o hardware. */
                r = clamp_int(r, -128, 127);
                g = clamp_int(g, -128, 127);
                b = clamp_int(b, -128, 127);
            } else {
                r = mask9_clamp_s8(r);
                g = mask9_clamp_s8(g);
                b = mask9_clamp_s8(b);
            }
            dst[x * 3 + 0] = (uint8_t)(r ^ 0x80);
            dst[x * 3 + 1] = (uint8_t)(g ^ 0x80);
            dst[x * 3 + 2] = (uint8_t)(b ^ 0x80);
        }
    }
    rc = 0;

done:
    if (stats) {
        stats->macroblocks = decoded_mb;
        stats->bits_used = br.pos;
        stats->bits_total = br.total_bits;
    }
    free(ypl);
    free(cbpl);
    free(crpl);
    return rc;
}
