#include "fmv.h"
#include "img_io.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

/* ---- Empacotamento FMVHD003 (kdtool fmv-pack) ---- */

static int json_get_str(const char *json, const char *key, char *out, size_t cap)
{
    char pat[128];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    if (*p != '"') return -1;
    p++;
    const char *end = strchr(p, '"');
    if (!end || (size_t)(end - p) >= cap) return -1;
    memcpy(out, p, (size_t)(end - p));
    out[end - p] = '\0';
    return 0;
}

static int json_get_u32(const char *json, const char *key, uint32_t *out)
{
    char pat[128];
    snprintf(pat, sizeof pat, "\"%s\"", key);
    const char *p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p == ' ' || *p == '\t' || *p == ':') p++;
    if (!isdigit((unsigned char)*p)) return -1;
    char *end;
    errno = 0;
    unsigned long v = strtoul(p, &end, 10);
    if (errno || v > UINT32_MAX || !strchr(",} \t\r\n", *end)) return -1;
    *out = (uint32_t)v;
    return 0;
}

static void compute_signature_rgb(const uint8_t *rgb, int src_w, int src_h,
                                  int sw, int sh, uint8_t *out)
{
    for (int gy = 0; gy < sh; ++gy) {
        const int ya = gy * src_h / sh, yb = (gy + 1) * src_h / sh;
        for (int gx = 0; gx < sw; ++gx) {
            const int xa = gx * src_w / sw, xb = (gx + 1) * src_w / sw;
            uint64_t sum = 0;
            uint32_t n = 0;
            for (int y = ya; y < yb; ++y) {
                for (int x = xa; x < xb; ++x) {
                    const uint8_t *px = rgb + ((size_t)y * (size_t)src_w + (size_t)x) * 3u;
                    const uint32_t r = px[0], g = px[1], b = px[2];
                    sum += (r * 77u + g * 150u + b * 29u) >> 8;
                    ++n;
                }
            }
            out[gy * sw + gx] = (uint8_t)(n ? sum / n : 0);
        }
    }
}

static int parse_int_strict(const char *s, int *out)
{
    if (!s || !*s) return -1;
    char *end = NULL;
    errno = 0;
    long v = strtol(s, &end, 10);
    if (errno || *end != '\0' || v < INT_MIN || v > INT_MAX) return -1;
    *out = (int)v;
    return 0;
}

static int update_liste_txt(const char *fmv_hd_root, const char *name)
{
    char list_path[2048];
    snprintf(list_path, sizeof list_path, "%s/liste.txt", fmv_hd_root);

    size_t len = 0;
    uint8_t *raw = fmv_read_file_all(list_path, &len);
    int found = 0;
    int ends_nl = 1;

    if (raw) {
        if (len > 0 && raw[len - 1] != '\n' && raw[len - 1] != '\r') ends_nl = 0;
        char *txt = (char *)raw;
        char *p = txt;
        while (*p) {
            while (*p == '\r' || *p == '\n') p++;
            if (!*p) break;
            char *eol = p;
            while (*eol && *eol != '\r' && *eol != '\n') eol++;
            char saved = *eol;
            *eol = '\0';
            if (strcmp(p, name) == 0) {
                found = 1;
                break;
            }
            *eol = saved;
            p = eol;
        }
        free(raw);
    }

    if (found) return 0;

    FILE *fp = fmv_fopen(list_path, "ab");
    if (!fp) {
        fprintf(stderr, "fmv-pack: erro ao atualizar %s\n", list_path);
        return -1;
    }
    if (!ends_nl) fputc('\n', fp);
    fprintf(fp, "%s\n", name);
    int ok = (fclose(fp) == 0);
    return ok ? 0 : -1;
}

int fmv_pack_cmd(int raw_argc, char **raw_argv)
{
    int argc = 0;
    char **argv = fmv_utf8_argv(&argc, raw_argc, raw_argv);
    if (!argv) return 1;

    const char *extract_dir = NULL;
    const char *hd_dir = NULL;
    const char *out_root = NULL;
    int sub = 1;
    int lba_delay = 0;
    /* O jogo mostra cada quadro cerca de 2,4 quadros depois de ler os setores
     * dele. Medido no SC00: com 23 a 25 setores o runtime aceita 100%. */
    int lba_offset = 24;
    int quality = 90;

    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--sub") == 0) {
            if (i + 1 >= argc || parse_int_strict(argv[++i], &sub) != 0) {
                fprintf(stderr, "fmv-pack: --sub inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strncmp(argv[i], "--sub=", 6) == 0) {
            if (parse_int_strict(argv[i] + 6, &sub) != 0) {
                fprintf(stderr, "fmv-pack: --sub inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strcmp(argv[i], "--lba-delay") == 0) {
            if (i + 1 >= argc || parse_int_strict(argv[++i], &lba_delay) != 0) {
                fprintf(stderr, "fmv-pack: --lba-delay inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strncmp(argv[i], "--lba-delay=", 12) == 0) {
            if (parse_int_strict(argv[i] + 12, &lba_delay) != 0) {
                fprintf(stderr, "fmv-pack: --lba-delay inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strcmp(argv[i], "--lba-offset") == 0) {
            if (i + 1 >= argc || parse_int_strict(argv[++i], &lba_offset) != 0) {
                fprintf(stderr, "fmv-pack: --lba-offset inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strcmp(argv[i], "--quality") == 0) {
            if (i + 1 >= argc || parse_int_strict(argv[++i], &quality) != 0) {
                fprintf(stderr, "fmv-pack: --quality inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (strncmp(argv[i], "--quality=", 10) == 0) {
            if (parse_int_strict(argv[i] + 10, &quality) != 0) {
                fprintf(stderr, "fmv-pack: --quality inválido\n");
                fmv_free_utf8_argv(argc, argv);
                return 2;
            }
        } else if (!extract_dir) {
            extract_dir = argv[i];
        } else if (!hd_dir) {
            hd_dir = argv[i];
        } else if (!out_root) {
            out_root = argv[i];
        } else {
            fprintf(stderr, "fmv-pack: argumento inesperado: %s\n", argv[i]);
            fmv_free_utf8_argv(argc, argv);
            return 2;
        }
    }

    if (!extract_dir || !hd_dir || !out_root) {
        fprintf(stderr,
                "uso: kdtool fmv-pack <dir_extracao> <dir_frames_hd> <raiz_fmv_hd> "
                "[--sub N] [--lba-offset S] [--lba-delay D] [--quality Q]\n");
        fmv_free_utf8_argv(argc, argv);
        return 2;
    }
    if (sub < 1 || sub > INT_MAX / 2 || quality < 1 || quality > 100) {
        fprintf(stderr, "fmv-pack: parâmetros fora da faixa (sub>=1, quality 1..100)\n");
        fmv_free_utf8_argv(argc, argv);
        return 2;
    }

    if (strlen(extract_dir) > 1800 || strlen(hd_dir) > 1800 || strlen(out_root) > 1800) {
        fprintf(stderr, "fmv-pack: caminho longo demais\n");
        fmv_free_utf8_argv(argc, argv);
        return 2;
    }

    char json_path[2048], csv_path[2048];
    snprintf(json_path, sizeof json_path, "%s/movie.json", extract_dir);
    snprintf(csv_path, sizeof csv_path, "%s/frames.csv", extract_dir);

    size_t jlen = 0;
    uint8_t *jraw = fmv_read_file_all(json_path, &jlen);
    if (!jraw) {
        fprintf(stderr, "fmv-pack: erro ao ler %s\n", json_path);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }
    const char *jtxt = (const char *)jraw;
    char name[128] = {0};
    uint32_t lba_lo = 0, lba_hi = 0, fps_num = 15, fps_den = 1;
    uint32_t src_w = 320, src_h = 240, frames = 0;
    int j_ok = (json_get_str(jtxt, "name", name, sizeof name) == 0 &&
                json_get_u32(jtxt, "lba_lo", &lba_lo) == 0 &&
                json_get_u32(jtxt, "lba_hi", &lba_hi) == 0 &&
                json_get_u32(jtxt, "frames", &frames) == 0);
    j_ok &= !json_get_u32(jtxt, "fps_num", &fps_num);
    j_ok &= !json_get_u32(jtxt, "fps_den", &fps_den);
    j_ok &= !json_get_u32(jtxt, "width", &src_w);
    j_ok &= !json_get_u32(jtxt, "height", &src_h);
    free(jraw);

    if (!j_ok || frames == 0 || lba_hi < lba_lo ||
        !fmv_valid_name(name) || lba_hi > INT32_MAX ||
        frames > (64u * 1024 * 1024 - 64) / 196 ||
        src_w != 320 || src_h != 240 || fps_num != 15 || fps_den != 1 ||
        (uint64_t)frames * (uint64_t)sub > (uint64_t)INT_MAX - 32u) {
        fprintf(stderr, "fmv-pack: movie.json inválido em %s\n", json_path);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    /* Lê frames.csv */
    size_t clen = 0;
    uint8_t *craw = fmv_read_file_all(csv_path, &clen);
    if (!craw) {
        fprintf(stderr, "fmv-pack: erro ao ler %s\n", csv_path);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }
    int32_t *first_lbas = (int32_t *)malloc((size_t)frames * sizeof(int32_t));
    int32_t *last_lbas  = (int32_t *)malloc((size_t)frames * sizeof(int32_t));
    if (!first_lbas || !last_lbas) {
        free(craw); free(first_lbas); free(last_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    uint32_t csv_count = 0;
    char *cp = (char *)craw;
    while (*cp) {
        while (*cp == '\r' || *cp == '\n' || *cp == ' ' || *cp == '\t') cp++;
        if (!*cp) break;
        char *eol = cp;
        while (*eol && *eol != '\r' && *eol != '\n') eol++;
        if (*eol) *eol++ = '\0';
        if (isdigit((unsigned char)*cp)) {
            unsigned long fn = 0;
            long fl = 0, ll = 0;
            if (sscanf(cp, "%lu,%ld,%ld", &fn, &fl, &ll) == 3 && fn == csv_count &&
                csv_count < frames && fl >= (long)lba_lo && ll >= fl && ll <= (long)lba_hi &&
                (!csv_count || fl > last_lbas[csv_count - 1])) {
                first_lbas[csv_count] = (int32_t)fl;
                last_lbas[csv_count] = (int32_t)ll;
                csv_count++;
            } else {
                fprintf(stderr, "fmv-pack: linha inválida no frames.csv: %s\n", cp);
                free(craw); free(first_lbas); free(last_lbas);
                fmv_free_utf8_argv(argc, argv);
                return 1;
            }
        }
        cp = eol;
    }
    free(craw);

    if (csv_count != frames) {
        fprintf(stderr, "fmv-pack: frames.csv tem %u linhas, esperado %u\n", csv_count, frames);
        free(first_lbas); free(last_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    /* Calcula LBAs deslocados por --lba-delay (quadros) e --lba-offset (setores), com extrapolação estritamente crescente. */
    int32_t *out_lbas = (int32_t *)malloc((size_t)frames * sizeof(int32_t));
    if (!out_lbas) {
        free(first_lbas); free(last_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }
    /* Um quadro isolado não tem intervalo medido: 150 setores/s a 15 fps. */
    int64_t step_end = frames > 1 ? first_lbas[frames-1] - first_lbas[frames-2] : 10;
    int64_t step_start = frames > 1 ? first_lbas[1] - first_lbas[0] : 10;

    for (uint32_t f = 0; f < frames; f++) {
        int64_t idx = (int64_t)f + (int64_t)lba_delay;
        int64_t v = 0;
        if (idx < 0) {
            v = (int64_t)first_lbas[0] + idx * step_start;
        } else if (idx >= (int64_t)frames) {
            v = (int64_t)first_lbas[frames - 1] + (idx - (int64_t)(frames - 1)) * step_end;
        } else {
            v = (int64_t)first_lbas[idx];
        }
        v += lba_offset;
        if (v < 0 || v > (1 << 30)) {
            fprintf(stderr, "fmv-pack: LBA extrapolado fora do limite: %lld\n", (long long)v);
            free(first_lbas); free(last_lbas); free(out_lbas);
            fmv_free_utf8_argv(argc, argv);
            return 1;
        }
        out_lbas[f] = (int32_t)v;
    }
    free(first_lbas);
    free(last_lbas);

    /* Calcula assinaturas 16x12 dos quadros nativos extraídos. */
    const int sw = 16, sh = 12;
    const size_t sig_sz = (size_t)sw * (size_t)sh;
    uint8_t *sigs = (uint8_t *)malloc((size_t)frames * sig_sz);
    if (!sigs) {
        free(out_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    for (uint32_t f = 0; f < frames; f++) {
        char fpath[2200];
        snprintf(fpath, sizeof fpath, "%s/frames/%06u.png", extract_dir, f);
        int w = 0, h = 0;
        uint8_t *rgb = fmv_read_image_rgb(fpath, &w, &h);
        if (!rgb || (uint32_t)w != src_w || (uint32_t)h != src_h) {
            fprintf(stderr, "fmv-pack: erro ao ler quadro fonte %s (esperado %ux%u)\n",
                    fpath, src_w, src_h);
            free(rgb);
            free(sigs);
            free(out_lbas);
            fmv_free_utf8_argv(argc, argv);
            return 1;
        }
        compute_signature_rgb(rgb, w, h, sw, sh, sigs + (size_t)f * sig_sz);
        free(rgb);
    }

    /* Prepara diretórios de saída e verifica/converte quadros HD. */
    char out_movie_dir[2048], out_frames_dir[2200];
    snprintf(out_movie_dir, sizeof out_movie_dir, "%s/%s", out_root, name);
    snprintf(out_frames_dir, sizeof out_frames_dir, "%s/frames", out_movie_dir);
    if (fmv_mkdir_p(out_frames_dir) != 0) {
        fprintf(stderr, "fmv-pack: erro ao criar %s\n", out_frames_dir);
        free(sigs); free(out_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    uint32_t total_hd = frames * (uint32_t)sub;
    for (uint32_t i = 0; i < total_hd; i++) {
        static const char *const k_exts[] = { "png", "jpg", "jpeg", "PNG", "JPG", "JPEG" };
        char in_path[2200];
        int found = 0;
        for (size_t e = 0; e < sizeof k_exts / sizeof k_exts[0]; e++) {
            snprintf(in_path, sizeof in_path, "%s/%06u.%s", hd_dir, i, k_exts[e]);
            if (fmv_file_exists(in_path)) { found = 1; break; }
        }
        if (!found) {
            fprintf(stderr, "fmv-pack: quadro HD ausente: %s/%06u.{png,jpg}\n", hd_dir, i);
            free(sigs); free(out_lbas);
            fmv_free_utf8_argv(argc, argv);
            return 1;
        }
        int hw = 0, hh = 0;
        uint8_t *hrgb = fmv_read_image_rgb(in_path, &hw, &hh);
        if (!hrgb || hw <= 0 || hh <= 0 || hw > 8192 || hh > 8192) {
            fprintf(stderr, "fmv-pack: falha ao decodificar quadro HD: %s\n", in_path);
            free(hrgb); free(sigs); free(out_lbas);
            fmv_free_utf8_argv(argc, argv);
            return 1;
        }
        char out_jpg[2300];
        snprintf(out_jpg, sizeof out_jpg, "%s/%06u.jpg", out_frames_dir, i);
        int wrc = fmv_write_jpg_rgb(out_jpg, hw, hh, hrgb, quality);
        free(hrgb);
        if (wrc != 0) {
            fprintf(stderr, "fmv-pack: falha ao gravar %s\n", out_jpg);
            free(sigs); free(out_lbas);
            fmv_free_utf8_argv(argc, argv);
            return 1;
        }
    }

    /* Grava index.bin (FMVHD003 packed little-endian, 64 bytes de cabeçalho). */
    char idx_path[2200];
    snprintf(idx_path, sizeof idx_path, "%s/index.bin", out_movie_dir);
    FILE *ifp = fmv_fopen(idx_path, "wb");
    if (!ifp) {
        fprintf(stderr, "fmv-pack: erro ao abrir %s\n", idx_path);
        free(sigs); free(out_lbas);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    uint8_t hdr[64];
    memcpy(hdr + 0, "FMVHD003", 8);
    put_le32(hdr + 8,  frames);
    put_le32(hdr + 12, (uint32_t)sw);
    put_le32(hdr + 16, (uint32_t)sh);
    put_le32(hdr + 20, (uint32_t)sub);
    put_le32(hdr + 24, fps_num);
    put_le32(hdr + 28, fps_den);
    put_le32(hdr + 32, src_w);
    put_le32(hdr + 36, src_h);
    put_le32(hdr + 40, src_w);  /* disp_w */
    put_le32(hdr + 44, src_h);  /* disp_h */
    put_le32(hdr + 48, 0u);     /* off_x */
    put_le32(hdr + 52, 0u);     /* off_y */
    put_le32(hdr + 56, lba_lo);
    put_le32(hdr + 60, lba_hi);

    int write_ok = (fwrite(hdr, 1, sizeof hdr, ifp) == sizeof hdr);
    if (write_ok && fwrite(sigs, 1, (size_t)frames * sig_sz, ifp) != (size_t)frames * sig_sz)
        write_ok = 0;
    for (uint32_t f = 0; f < frames && write_ok; f++) {
        uint8_t lb[4];
        put_le32(lb, (uint32_t)out_lbas[f]);
        if (fwrite(lb, 1, 4, ifp) != 4) write_ok = 0;
    }
    if (fclose(ifp) != 0) write_ok = 0;

    free(sigs);
    free(out_lbas);

    if (!write_ok) {
        fprintf(stderr, "fmv-pack: erro ao gravar %s\n", idx_path);
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    if (update_liste_txt(out_root, name) != 0) {
        fmv_free_utf8_argv(argc, argv);
        return 1;
    }

    printf("%s: empacotado FMVHD003 (%u fonte, %u HD sub=%d, delay=%d, offset=%d, q=%d, LBA %u..%u)\n",
           name, frames, total_hd, sub, lba_delay, lba_offset, quality, lba_lo, lba_hi);
    fmv_free_utf8_argv(argc, argv);
    return 0;
}
