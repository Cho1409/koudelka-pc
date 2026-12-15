/*
 * fmv.c - extração de filmes STR (MDEC v2) e empacotamento FMVHD003.
 */
#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#endif

#include "fmv.h"
#include "img_io.h"
#include "mdec_v2.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SECTOR_USER 2048u
#define SECTOR_RAW  2352u
#define STR_HDR_SIZE 32u
#define STR_PAYLOAD_PER_SECTOR (SECTOR_USER - STR_HDR_SIZE)

static const uint8_t k_cd_sync[12] = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00
};

static uint16_t get_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t get_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

int fmv_valid_name(const char *name)
{
    if (!*name || strlen(name) >= 128) return 0;
    for (; *name; ++name)
        if (!isalnum((unsigned char)*name) && *name != '_' && *name != '-') return 0;
    return 1;
}

static int ends_with_ci(const char *s, const char *suf)
{
    size_t ls = strlen(s), lf = strlen(suf);
    if (lf > ls) return 0;
    for (size_t i = 0; i < lf; i++) {
        if (tolower((unsigned char)s[ls - lf + i]) != tolower((unsigned char)suf[i]))
            return 0;
    }
    return 1;
}

static int strcasecmp_ascii(const char *a, const char *b)
{
    while (*a && *b) {
        int ca = tolower((unsigned char)*a);
        int cb = tolower((unsigned char)*b);
        if (ca != cb) return ca - cb;
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

/* ---- Leitor de disco bruto (.cue / .bin) com suporte UTF-8 ---- */

typedef struct {
    FILE *fp;
    uint32_t  total_sectors;
    uint32_t  data_offset_sectors;
} fmv_disc;

static int parse_msf(const char *s, uint32_t *frames_out)
{
    unsigned m = 0, sec = 0, f = 0;
    if (sscanf(s, "%u:%u:%u", &m, &sec, &f) != 3) return -1;
    *frames_out = m * 4500u + sec * 75u + f;
    return 0;
}

static int resolve_cue(const char *cue_path, char *bin_out, size_t cap, uint32_t *offset_out)
{
    size_t len = 0;
    uint8_t *raw = fmv_read_file_all(cue_path, &len);
    if (!raw) {
        fprintf(stderr, "fmv-extract: erro ao ler .cue: %s\n", cue_path);
        return -1;
    }
    const char *txt = (const char *)raw;
    if (len >= 3 && !memcmp(txt, "\xef\xbb\xbf", 3)) txt += 3;
    char file_ref[1024];
    file_ref[0] = '\0';
    int in_track1 = 0;
    *offset_out = 0;
    const char *p = txt;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
        if (!*p) break;
        const char *eol = p;
        while (*eol && *eol != '\r' && *eol != '\n') eol++;
        size_t l = (size_t)(eol - p);
        char line[1200];
        if (l >= sizeof line) l = sizeof line - 1;
        memcpy(line, p, l);
        line[l] = '\0';
        p = eol;

        if (!file_ref[0] && strncmp(line, "FILE", 4) == 0 &&
            (line[4] == ' ' || line[4] == '\t')) {
            const char *q = line + 5;
            while (*q == ' ' || *q == '\t') q++;
            if (*q == '"') {
                q++;
                const char *end = strchr(q, '"');
                if (end && (size_t)(end - q) < sizeof file_ref) {
                    memcpy(file_ref, q, (size_t)(end - q));
                    file_ref[end - q] = '\0';
                }
            } else {
                const char *end = q;
                while (*end && *end != ' ' && *end != '\t') end++;
                if ((size_t)(end - q) < sizeof file_ref) {
                    memcpy(file_ref, q, (size_t)(end - q));
                    file_ref[end - q] = '\0';
                }
            }
        } else if (strncmp(line, "TRACK", 5) == 0 && (line[5] == ' ' || line[5] == '\t')) {
            unsigned tnum = 0;
            char tmode[64] = {0};
            if (sscanf(line + 5, "%u %63s", &tnum, tmode) >= 1) {
                if (tnum == 1) {
                    in_track1 = 1;
                } else {
                    in_track1 = 0;
                }
            }
        } else if (in_track1 && strncmp(line, "INDEX", 5) == 0 &&
                   (line[5] == ' ' || line[5] == '\t')) {
            unsigned idx = 0;
            char msf_str[32] = {0};
            if (sscanf(line + 5, "%u %31s", &idx, msf_str) == 2) {
                uint32_t val = 0;
                if (parse_msf(msf_str, &val) == 0) {
                    if (idx == 1) *offset_out = val;
                }
            }
        }
    }
    free(raw);

    if (!file_ref[0]) {
        fprintf(stderr, "fmv-extract: diretiva FILE não encontrada em %s\n", cue_path);
        return -1;
    }
    int is_abs = (file_ref[0] == '/' || file_ref[0] == '\\' ||
                  (isalpha((unsigned char)file_ref[0]) && file_ref[1] == ':'));
    if (is_abs) {
        if (strlen(file_ref) >= cap) return -1;
        strcpy(bin_out, file_ref);
    } else {
        const char *slash = NULL;
        for (const char *c = cue_path; *c; c++) {
            if (*c == '/' || *c == '\\') slash = c;
        }
        if (slash) {
            size_t dirlen = (size_t)(slash - cue_path + 1);
            if (dirlen + strlen(file_ref) >= cap) return -1;
            memcpy(bin_out, cue_path, dirlen);
            strcpy(bin_out + dirlen, file_ref);
        } else {
            if (strlen(file_ref) >= cap) return -1;
            strcpy(bin_out, file_ref);
        }
    }
    return 0;
}

static int fmv_disc_open(fmv_disc *d, const char *path)
{
    memset(d, 0, sizeof *d);

    char resolved[2048];
    const char *target = path;
    if (ends_with_ci(path, ".cue")) {
        if (resolve_cue(path, resolved, sizeof resolved, &d->data_offset_sectors) != 0)
            return -1;
        target = resolved;
    }

    FILE *fp = fmv_fopen(target, "rb");
    if (!fp) {
        fprintf(stderr, "fmv-extract: erro ao abrir imagem: %s\n", target);
        return -1;
    }
    if (fmv_fseek64(fp, 0, SEEK_END) != 0) { fclose(fp); return -1; }
    int64_t sz = fmv_ftell64(fp);
    if (sz < (int64_t)SECTOR_RAW || fmv_fseek64(fp, 0, SEEK_SET) != 0) {
        fclose(fp);
        fprintf(stderr, "fmv-extract: imagem inválida ou vazia: %s\n", target);
        return -1;
    }
    uint8_t head[16] = {0};
    if (fread(head, 1, sizeof head, fp) != sizeof head) { fclose(fp); return -1; }
    if (memcmp(head, k_cd_sync, sizeof k_cd_sync) != 0 || (sz % (int64_t)SECTOR_RAW) != 0) {
        fclose(fp);
        fprintf(stderr, "fmv-extract: esperado BIN bruto de 2352 bytes/setor: %s\n", target);
        return -1;
    }
    d->fp = fp;
    d->total_sectors = (uint32_t)(sz / (int64_t)SECTOR_RAW);
    return 0;
}

static void fmv_disc_close(fmv_disc *d)
{
    if (d->fp) fclose(d->fp);
    memset(d, 0, sizeof *d);
}

static int fmv_disc_read_raw(fmv_disc *d, uint32_t lba, uint8_t raw[SECTOR_RAW])
{
    if (lba >= d->total_sectors || d->data_offset_sectors >= d->total_sectors - lba) return -1;
    uint32_t phys = lba + d->data_offset_sectors;
    if (fmv_fseek64(d->fp, (int64_t)phys * (int64_t)SECTOR_RAW, SEEK_SET) != 0) return -1;
    return fread(raw, 1, SECTOR_RAW, d->fp) == SECTOR_RAW ? 0 : -1;
}

static int fmv_disc_read_user(fmv_disc *d, uint32_t lba, uint8_t user[SECTOR_USER])
{
    uint8_t raw[SECTOR_RAW];
    if (fmv_disc_read_raw(d, lba, raw) != 0) return -1;
    if (memcmp(raw, k_cd_sync, sizeof k_cd_sync) != 0) return -1;
    if (raw[15] == 1) memcpy(user, raw + 16, SECTOR_USER);
    else if (raw[15] == 2) memcpy(user, raw + 24, SECTOR_USER);
    else return -1;
    return 0;
}

typedef struct {
    char     name[256];
    uint32_t lba;
    uint32_t size;
    int      is_dir;
} iso_entry;

static int iso_list_dir(fmv_disc *d, uint32_t dir_lba, uint32_t dir_size,
                        iso_entry **out, int *count_out)
{
    uint32_t nsec = (dir_size + SECTOR_USER - 1u) / SECTOR_USER;
    int cap = 32, n = 0;
    iso_entry *v = (iso_entry *)malloc((size_t)cap * sizeof *v);
    if (!v) return -1;
    uint8_t sec[SECTOR_USER];
    for (uint32_t s = 0; s < nsec; s++) {
        if (fmv_disc_read_user(d, dir_lba + s, sec) != 0) { free(v); return -1; }
        uint32_t off = 0;
        while (off < SECTOR_USER) {
            uint8_t len = sec[off];
            if (len == 0) break;
            if (off + len > SECTOR_USER || len < 34) break;
            const uint8_t *r = sec + off;
            uint8_t nlen = r[32];
            if (33u + nlen > len) { free(v); return -1; }
            const char *nm = (const char *)(r + 33);
            if (!(nlen == 1 && (nm[0] == 0 || nm[0] == 1))) {
                if (n == cap) {
                    cap *= 2;
                    iso_entry *nv = (iso_entry *)realloc(v, (size_t)cap * sizeof *v);
                    if (!nv) { free(v); return -1; }
                    v = nv;
                }
                iso_entry *e = &v[n++];
                size_t copy_n = nlen < sizeof e->name - 1 ? nlen : sizeof e->name - 1;
                memcpy(e->name, nm, copy_n);
                e->name[copy_n] = '\0';
                e->lba = get_le32(r + 2);
                e->size = get_le32(r + 10);
                e->is_dir = (r[25] & 0x02) != 0;
            }
            off += len;
        }
    }
    *out = v;
    *count_out = n;
    return 0;
}

static void base_movie_name(const char *iso_name, char *out, size_t cap)
{
    snprintf(out, cap, "%s", iso_name);
    char *semi = strchr(out, ';');
    if (semi) *semi = '\0';
    size_t l = strlen(out);
    if (l >= 4 && strcasecmp_ascii(out + l - 4, ".str") == 0) {
        out[l - 4] = '\0';
    }
}

static int find_movie_dir(fmv_disc *d, iso_entry *movie_dir_out)
{
    uint8_t pvd[SECTOR_USER];
    if (fmv_disc_read_user(d, 16, pvd) != 0) return -1;
    if (pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) return -1;
    uint32_t root_lba = get_le32(pvd + 156 + 2);
    uint32_t root_size = get_le32(pvd + 156 + 10);

    iso_entry *entries = NULL;
    int n = 0;
    if (iso_list_dir(d, root_lba, root_size, &entries, &n) != 0) return -1;
    int found = 0;
    for (int i = 0; i < n; i++) {
        if (entries[i].is_dir && strcasecmp_ascii(entries[i].name, "MOVIE") == 0) {
            *movie_dir_out = entries[i];
            found = 1;
            break;
        }
    }
    free(entries);
    return found ? 0 : -1;
}

/* ---- Extração de um filme STR ---- */

typedef struct {
    uint32_t frame_no;
    uint16_t nchunks;
    uint32_t used_size;
    uint16_t width;
    uint16_t height;
    uint32_t first_lba;
    uint32_t last_lba;
    uint8_t *buf;
    size_t   buf_cap;
    uint8_t *seen;
    size_t   seen_cap;
    uint16_t chunks_seen;
} str_frame_asm;

/* Limpeza do quadro antes de ampliar (ver mdec_v2.h). Padrão dos pacotes HD. */
static mdec_post g_post = {2, 1};

static int flush_str_frame(str_frame_asm *fa, const char *frames_dir, FILE *csv_fp,
                           uint32_t *out_idx, uint32_t *movie_w, uint32_t *movie_h,
                           uint32_t *decode_errors, uint64_t *total_k_over)
{
    if (fa->frame_no == 0 || fa->nchunks == 0) return 0;

    if (fa->chunks_seen != fa->nchunks) {
        fprintf(stderr, "aviso: quadro %u incompleto (%u/%u chunks)\n",
                fa->frame_no, fa->chunks_seen, fa->nchunks);
        (*decode_errors)++;
        return 0;
    }
    size_t max_bytes = (size_t)fa->nchunks * STR_PAYLOAD_PER_SECTOR;
    if (fa->used_size < 10u || fa->used_size > max_bytes ||
        fa->width != 320 || fa->height != 240) {
        fprintf(stderr, "aviso: cabeçalho inválido no quadro %u (bytes=%u, %ux%u)\n",
                fa->frame_no, fa->used_size, fa->width, fa->height);
        (*decode_errors)++;
        return 0;
    }

    size_t rgb_bytes = (size_t)fa->width * (size_t)fa->height * 3u;
    uint8_t *rgb = (uint8_t *)malloc(rgb_bytes);
    if (!rgb) return -1;

    mdec_stats st;
    int rc = mdec_decode_v2_ex(fa->buf, fa->used_size, (int)fa->width, (int)fa->height, rgb, &st,
                               &g_post);
    *total_k_over += st.k_overflows;
    if (rc != 0) {
        fprintf(stderr, "erro MDEC no quadro %u (mb=%u, bits=%u/%u)\n",
                fa->frame_no, st.macroblocks, st.bits_used, st.bits_total);
        (*decode_errors)++;
        free(rgb);
        return 0;
    }

    if (*movie_w == 0) {
        *movie_w = fa->width;
        *movie_h = fa->height;
    }

    char png_path[2300];
    snprintf(png_path, sizeof png_path, "%s/%06u.png", frames_dir, *out_idx);
    if (fmv_write_png_rgb(png_path, (int)fa->width, (int)fa->height, rgb) != 0) {
        fprintf(stderr, "fmv-extract: erro ao gravar %s\n", png_path);
        free(rgb);
        return -1;
    }
    free(rgb);

    fprintf(csv_fp, "%u,%u,%u\n", *out_idx, fa->first_lba, fa->last_lba);
    (*out_idx)++;
    return 0;
}

static int reset_frame_asm(str_frame_asm *fa, uint32_t frame_no, uint16_t nchunks,
                           uint32_t used_size, uint16_t w, uint16_t h, uint32_t lba)
{
    size_t need_buf = (size_t)nchunks * STR_PAYLOAD_PER_SECTOR;
    if (need_buf > fa->buf_cap) {
        uint8_t *nb = (uint8_t *)realloc(fa->buf, need_buf ? need_buf : 1);
        if (!nb) return -1;
        fa->buf = nb;
        fa->buf_cap = need_buf;
    }
    if ((size_t)nchunks > fa->seen_cap) {
        uint8_t *ns = (uint8_t *)realloc(fa->seen, nchunks ? nchunks : 1);
        if (!ns) return -1;
        fa->seen = ns;
        fa->seen_cap = nchunks;
    }
    if (nchunks > 0) memset(fa->seen, 0, nchunks);
    fa->frame_no = frame_no;
    fa->nchunks = nchunks;
    fa->used_size = used_size;
    fa->width = w;
    fa->height = h;
    fa->first_lba = lba;
    fa->last_lba = lba;
    fa->chunks_seen = 0;
    return 0;
}

static int extract_one_movie(fmv_disc *d, const iso_entry *e, const char *outdir)
{
    char name[256];
    base_movie_name(e->name, name, sizeof name);

    if (!fmv_valid_name(name) || strlen(outdir) > 1700) {
        fprintf(stderr, "fmv-extract: nome ou caminho inválido\n");
        return -1;
    }
    uint32_t lba_lo = e->lba;
    uint32_t nsec = (e->size + SECTOR_USER - 1u) / SECTOR_USER;
    uint32_t lba_hi = nsec > 0 ? (lba_lo + nsec - 1u) : lba_lo;

    char movie_dir[2048], frames_dir[2200], csv_path[2200], json_path[2200];
    snprintf(movie_dir, sizeof movie_dir, "%s/%s", outdir, name);
    snprintf(frames_dir, sizeof frames_dir, "%s/frames", movie_dir);
    if (fmv_mkdir_p(frames_dir) != 0) {
        fprintf(stderr, "fmv-extract: não foi possível criar %s\n", frames_dir);
        return -1;
    }
    snprintf(csv_path, sizeof csv_path, "%s/frames.csv", movie_dir);
    FILE *csv_fp = fmv_fopen(csv_path, "wb");
    if (!csv_fp) {
        fprintf(stderr, "fmv-extract: erro ao abrir %s\n", csv_path);
        return -1;
    }
    fprintf(csv_fp, "frame,first_lba,last_lba\n");

    str_frame_asm fa;
    memset(&fa, 0, sizeof fa);
    uint32_t out_idx = 0, movie_w = 0, movie_h = 0, decode_errors = 0;
    uint64_t total_k_over = 0;
    int io_err = 0;

    clock_t t0 = clock();
    for (uint32_t s = 0; s < nsec && !io_err; s++) {
        uint32_t lba = lba_lo + s;
        uint8_t raw[SECTOR_RAW];
        if (fmv_disc_read_raw(d, lba, raw) != 0) {
            fprintf(stderr, "fmv-extract: erro de leitura no setor %u\n", lba);
            io_err = 1;
            break;
        }
        if (memcmp(raw, k_cd_sync, sizeof k_cd_sync) != 0 || raw[15] != 2) continue;
        uint8_t submode = raw[18];
        if ((submode & 0x24u) != 0) continue; /* áudio (bit 2) ou Form 2 (bit 5) */

        const uint8_t *user = raw + 24;
        if (get_le16(user + 0) != 0x0160u || get_le16(user + 2) != 0x8001u) continue;

        uint16_t chunk    = get_le16(user + 4);
        uint16_t nchunks  = get_le16(user + 6);
        uint32_t frame_no = get_le32(user + 8);
        uint32_t used_sz  = get_le32(user + 12);
        uint16_t w        = get_le16(user + 16);
        uint16_t h        = get_le16(user + 18);

        if (nchunks == 0 || nchunks > 128 || chunk >= nchunks || frame_no == 0) {
            decode_errors++;
            continue;
        }
        if (fa.frame_no != frame_no) {
            if (fa.frame_no != 0) {
                if (flush_str_frame(&fa, frames_dir, csv_fp, &out_idx,
                                    &movie_w, &movie_h, &decode_errors, &total_k_over) != 0) {
                    io_err = 1;
                    break;
                }
            }
            if (frame_no != fa.frame_no + 1) decode_errors++;
            if (reset_frame_asm(&fa, frame_no, nchunks, used_sz, w, h, lba) != 0) {
                io_err = 1;
                break;
            }
        } else {
            if (nchunks != fa.nchunks || used_sz != fa.used_size ||
                w != fa.width || h != fa.height || fa.seen[chunk]) {
                decode_errors++;
                continue;
            }
            if (lba > fa.last_lba) fa.last_lba = lba;
        }

        if (!fa.seen[chunk]) {
            fa.seen[chunk] = 1;
            fa.chunks_seen++;
            memcpy(fa.buf + (size_t)chunk * STR_PAYLOAD_PER_SECTOR,
                   user + STR_HDR_SIZE, STR_PAYLOAD_PER_SECTOR);
        }
    }

    if (!io_err && fa.frame_no != 0) {
        if (flush_str_frame(&fa, frames_dir, csv_fp, &out_idx,
                            &movie_w, &movie_h, &decode_errors, &total_k_over) != 0) {
            io_err = 1;
        }
    }
    free(fa.buf);
    free(fa.seen);
    if (ferror(csv_fp)) io_err = 1;
    if (fclose(csv_fp) != 0) io_err = 1;

    if (!io_err && !decode_errors && out_idx) {
        snprintf(json_path, sizeof json_path, "%s/movie.json", movie_dir);
        FILE *jfp = fmv_fopen(json_path, "wb");
        if (!jfp) {
            io_err = 1;
        } else {
            fprintf(jfp,
                    "{\n"
                    "  \"name\": \"%s\",\n"
                    "  \"lba_lo\": %u,\n"
                    "  \"lba_hi\": %u,\n"
                    "  \"fps_num\": 15,\n"
                    "  \"fps_den\": 1,\n"
                    "  \"width\": %u,\n"
                    "  \"height\": %u,\n"
                    "  \"frames\": %u\n"
                    "}\n",
                    name, lba_lo, lba_hi, movie_w, movie_h, out_idx);
            if (ferror(jfp)) io_err = 1;
            if (fclose(jfp) != 0) io_err = 1;
        }
    }

    double secs = (double)(clock() - t0) / (double)CLOCKS_PER_SEC;
    printf("%s: %u quadros (%ux%u, LBA %u..%u), erros=%u, k_over=%llu, %.2fs\n",
           name, out_idx, movie_w, movie_h, lba_lo, lba_hi, decode_errors,
           (unsigned long long)total_k_over, secs);

    if (io_err || out_idx == 0 || decode_errors > 0) return -1;
    return 0;
}

int fmv_extract_cmd(int raw_argc, char **raw_argv)
{
    int argc = 0;
    char **argv = fmv_utf8_argv(&argc, raw_argc, raw_argv);
    if (!argv) return 1;

    const char *disc_path = NULL;
    const char *outdir = NULL;
    const char *filter = NULL;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--movie") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "fmv-extract: falta valor após --movie\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
            filter = argv[++i];
        } else if (strncmp(argv[i], "--movie=", 8) == 0) {
            filter = argv[i] + 8;
        } else if (strcmp(argv[i], "--deblock") == 0) {
            const char *v = i + 1 < argc ? argv[++i] : "";
            if (strlen(v) != 1 || v[0] < '0' || v[0] > '3') {
                fprintf(stderr, "fmv-extract: --deblock aceita 0 a 3\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
            g_post.deblock = v[0] - '0';
        } else if (strcmp(argv[i], "--chroma") == 0) {
            const char *v = i + 1 < argc ? argv[++i] : "";
            if (strcmp(v, "smooth") == 0) g_post.smooth_chroma = 1;
            else if (strcmp(v, "nearest") == 0) g_post.smooth_chroma = 0;
            else {
                fprintf(stderr, "fmv-extract: --chroma aceita smooth ou nearest\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strcmp(argv[i], "--raw") == 0) {
            g_post.deblock = 0;
            g_post.smooth_chroma = 0;
        } else if (!disc_path) {
            disc_path = argv[i];
        } else if (!outdir) {
            outdir = argv[i];
        } else {
            fprintf(stderr, "fmv-extract: argumento inesperado: %s\n", argv[i]);
            fmv_free_utf8_argv(argc, argv);
            return 2;
        }
    }
    if (!disc_path || !outdir) {
        fprintf(stderr, "uso: kdtool fmv-extract <disco.cue|bin> <dir_saida> [--movie NOME]\n"
                        "       [--deblock 0-3] [--chroma smooth|nearest] [--raw]\n");
        fmv_free_utf8_argv(argc, argv);
        return 2;
    }

    fmv_disc d;
    if (fmv_disc_open(&d, disc_path) != 0) {
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    iso_entry movie_dir;
    if (find_movie_dir(&d, &movie_dir) != 0) {
        fprintf(stderr, "fmv-extract: diretório /MOVIE não encontrado no disco\n");
        fmv_disc_close(&d);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    iso_entry *entries = NULL;
    int n = 0;
    if (iso_list_dir(&d, movie_dir.lba, movie_dir.size, &entries, &n) != 0) {
        fprintf(stderr, "fmv-extract: erro ao listar /MOVIE\n");
        fmv_disc_close(&d);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    int extracted = 0, failed = 0;
    for (int i = 0; i < n; i++) {
        if (entries[i].is_dir) continue;
        char clean[256];
        snprintf(clean, sizeof clean, "%s", entries[i].name);
        char *semi = strchr(clean, ';');
        if (semi) *semi = '\0';
        if (!ends_with_ci(clean, ".str")) continue;

        char short_name[256];
        base_movie_name(entries[i].name, short_name, sizeof short_name);
        if (filter && strcasecmp_ascii(filter, short_name) != 0 &&
            strcasecmp_ascii(filter, clean) != 0) {
            continue;
        }
        if (extract_one_movie(&d, &entries[i], outdir) != 0) failed++;
        extracted++;
    }

    free(entries);
    fmv_disc_close(&d);

    if (extracted == 0) {
        fprintf(stderr, "fmv-extract: nenhum arquivo .STR encontrado%s%s\n",
                filter ? " para " : "", filter ? filter : "");
        failed++;
    }
    fmv_free_utf8_argv(argc, argv);
    return failed ? 1 : 0;
}
