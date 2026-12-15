#include "img_io.h"
#include <stdlib.h>
#include <string.h>

/* ---- Escritor PNG mínimo (zlib stored blocks) ---- */

static void put_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

static uint32_t crc32_update(uint32_t crc, const uint8_t *buf, size_t len)
{
    static uint32_t table[256];
    if (!table[1]) {
        for (unsigned i = 0; i < 256; ++i) {
            uint32_t v = i;
            for (int b = 0; b < 8; ++b)
                v = (v >> 1) ^ ((v & 1) ? 0xEDB88320u : 0);
            table[i] = v;
        }
    }
    crc ^= 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i)
        crc = (crc >> 8) ^ table[(crc ^ buf[i]) & 255];
    return crc ^ 0xFFFFFFFFu;
}

static int write_png_chunk(FILE *fp, const char type[4], const uint8_t *data, uint32_t len)
{
    uint8_t hdr[8];
    put_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, fp) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, fp) != len) return -1;
    uint32_t crc = crc32_update(0u, (const uint8_t *)type, 4);
    if (len > 0) crc = crc32_update(crc, data, len);
    uint8_t tail[4];
    put_be32(tail, crc);
    return fwrite(tail, 1, 4, fp) == 4 ? 0 : -1;
}

int fmv_write_png_rgb(const char *utf8_path, int w, int h, const uint8_t *rgb)
{
    if (!utf8_path || w <= 0 || h <= 0 || !rgb) return -1;
    const size_t row_bytes = 1u + (size_t)w * 3u;
    const size_t raw_len = (size_t)h * row_bytes;
    const size_t nblocks = (raw_len + 65534u) / 65535u;
    const size_t zlen = 2u + nblocks * 5u + raw_len + 4u;

    uint8_t *zbuf = (uint8_t *)malloc(zlen);
    if (!zbuf) return -1;

    size_t zp = 0;
    zbuf[zp++] = 0x78u;
    zbuf[zp++] = 0x01u;

    uint32_t s1 = 1u, s2 = 0u;
    size_t pos = 0;
    int cur_y = 0;
    size_t cur_x = 0;
    const uint8_t *row_ptr = rgb;

    while (pos < raw_len) {
        size_t rem = raw_len - pos;
        size_t blk = rem > 65535u ? 65535u : rem;
        uint8_t bfinal = (pos + blk == raw_len) ? 1u : 0u;
        uint16_t len16 = (uint16_t)blk;
        uint16_t nlen16 = (uint16_t)(~len16);
        zbuf[zp++] = bfinal;
        zbuf[zp++] = (uint8_t)(len16 & 0xFFu);
        zbuf[zp++] = (uint8_t)(len16 >> 8);
        zbuf[zp++] = (uint8_t)(nlen16 & 0xFFu);
        zbuf[zp++] = (uint8_t)(nlen16 >> 8);

        for (size_t k = 0; k < blk; k++) {
            uint8_t byte_val;
            if (cur_x == 0) {
                byte_val = 0u; /* filtro None */
            } else {
                byte_val = row_ptr[cur_x - 1u];
            }
            zbuf[zp++] = byte_val;
            s1 = (s1 + byte_val) % 65521u;
            s2 = (s2 + s1) % 65521u;
            cur_x++;
            if (cur_x == row_bytes) {
                cur_x = 0;
                cur_y++;
                row_ptr = rgb + (size_t)cur_y * (size_t)w * 3u;
            }
        }
        pos += blk;
    }
    put_be32(zbuf + zp, (s2 << 16) | s1);
    zp += 4u;

    FILE *fp = fmv_fopen(utf8_path, "wb");
    if (!fp) { free(zbuf); return -1; }

    static const uint8_t k_png_sig[8] = { 137, 80, 78, 71, 13, 10, 26, 10 };
    int ok = (fwrite(k_png_sig, 1, 8, fp) == 8);

    uint8_t ihdr[13];
    put_be32(ihdr, (uint32_t)w);
    put_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8;  /* depth */
    ihdr[9] = 2;  /* RGB */
    ihdr[10] = 0; /* deflate */
    ihdr[11] = 0; /* filter */
    ihdr[12] = 0; /* no interlace */

    if (ok && write_png_chunk(fp, "IHDR", ihdr, 13) != 0) ok = 0;
    if (ok && write_png_chunk(fp, "IDAT", zbuf, (uint32_t)zp) != 0) ok = 0;
    if (ok && write_png_chunk(fp, "IEND", NULL, 0) != 0) ok = 0;

    if (fclose(fp) != 0) ok = 0;
    free(zbuf);
    return ok ? 0 : -1;
}
