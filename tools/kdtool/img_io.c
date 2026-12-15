/*
 * img_io.c - leitura/escrita de imagens (PNG/JPG) e helpers UTF-8 portáveis.
 */
#ifndef _WIN32
#define _FILE_OFFSET_BITS 64
#define _POSIX_C_SOURCE 200809L
#endif

#include "img_io.h"

#include <errno.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <direct.h>
#else
#include <sys/stat.h>
#include <sys/types.h>
#endif

#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#endif
#define STB_IMAGE_STATIC
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_MAX_DIMENSIONS 8192
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include "vendor/stb_image.h"
#if defined(__clang__) || defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

/* ---- Helpers UTF-8 e sistema de arquivos ---- */

#ifdef _WIN32
static wchar_t *utf8_to_wide(const char *s)
{
    if (!s) return NULL;
    int need = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    if (need <= 0) return NULL;
    wchar_t *w = (wchar_t *)malloc((size_t)need * sizeof(wchar_t));
    if (!w) return NULL;
    if (MultiByteToWideChar(CP_UTF8, 0, s, -1, w, need) <= 0) {
        free(w);
        return NULL;
    }
    return w;
}

static char *wide_to_utf8(const wchar_t *w)
{
    if (!w) return NULL;
    int need = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    if (need <= 0) return NULL;
    char *s = (char *)malloc((size_t)need);
    if (!s) return NULL;
    if (WideCharToMultiByte(CP_UTF8, 0, w, -1, s, need, NULL, NULL) <= 0) {
        free(s);
        return NULL;
    }
    return s;
}
#endif

FILE *fmv_fopen(const char *utf8_path, const char *mode)
{
#ifdef _WIN32
    wchar_t *wp = utf8_to_wide(utf8_path);
    wchar_t *wm = utf8_to_wide(mode);
    FILE *fp = NULL;
    if (wp && wm) fp = _wfopen(wp, wm);
    free(wp);
    free(wm);
    return fp;
#else
    return fopen(utf8_path, mode);
#endif
}

int fmv_file_exists(const char *utf8_path)
{
    FILE *fp = fmv_fopen(utf8_path, "rb");
    if (!fp) return 0;
    fclose(fp);
    return 1;
}

static int mkdir_one(const char *utf8_path)
{
#ifdef _WIN32
    wchar_t *wp = utf8_to_wide(utf8_path);
    if (!wp) return -1;
    int rc = _wmkdir(wp);
    int err = errno;
    free(wp);
    if (rc == 0 || err == EEXIST) return 0;
    /* Diretórios raiz/drive ou já existentes via GetFileAttributesW */
    wchar_t *wp2 = utf8_to_wide(utf8_path);
    if (wp2) {
        DWORD attr = GetFileAttributesW(wp2);
        free(wp2);
        if (attr != INVALID_FILE_ATTRIBUTES && (attr & FILE_ATTRIBUTE_DIRECTORY))
            return 0;
    }
    return -1;
#else
    if (mkdir(utf8_path, 0755) == 0 || errno == EEXIST) return 0;
    return -1;
#endif
}

int fmv_mkdir_p(const char *utf8_path)
{
    if (!utf8_path || !utf8_path[0]) return -1;
    size_t len = strlen(utf8_path);
    char *buf = (char *)malloc(len + 1);
    if (!buf) return -1;
    memcpy(buf, utf8_path, len + 1);

    size_t i = 0;
#ifdef _WIN32
    if ((buf[0] == '\\' || buf[0] == '/') && (buf[1] == '\\' || buf[1] == '/')) {
        i = 2;
        while (buf[i] && buf[i] != '\\' && buf[i] != '/') i++;
        if (buf[i]) i++;
        while (buf[i] && buf[i] != '\\' && buf[i] != '/') i++;
    } else if (((buf[0] >= 'A' && buf[0] <= 'Z') || (buf[0] >= 'a' && buf[0] <= 'z')) &&
               buf[1] == ':') {
        i = 2;
    }
#endif
    for (; buf[i]; i++) {
        if ((buf[i] == '/' || buf[i] == '\\') && i > 0) {
            char saved = buf[i];
            buf[i] = '\0';
            if (mkdir_one(buf) != 0) {
                free(buf);
                return -1;
            }
            buf[i] = saved;
        }
    }
    int rc = mkdir_one(buf);
    free(buf);
    return rc;
}

int fmv_fseek64(FILE *fp, int64_t offset, int whence)
{
#ifdef _WIN32
    return _fseeki64(fp, offset, whence);
#else
    return fseeko(fp, (off_t)offset, whence);
#endif
}

int64_t fmv_ftell64(FILE *fp)
{
#ifdef _WIN32
    return (int64_t)_ftelli64(fp);
#else
    return (int64_t)ftello(fp);
#endif
}

char **fmv_utf8_argv(int *argc_out, int fallback_argc, char **fallback_argv)
{
#ifdef _WIN32
    const wchar_t *cmd = GetCommandLineW();
    if (cmd) {
        /* Parser compatível com CommandLineToArgvW (sem depender de shell32). */
        int cap = 16, n = 0;
        char **argv = (char **)calloc((size_t)cap, sizeof(char *));
        size_t wcap = wcslen(cmd) + 1;
        wchar_t *wbuf = (wchar_t *)malloc(wcap * sizeof(wchar_t));
        if (argv && wbuf) {
            const wchar_t *p = cmd;
            int ok = 1;
            while (*p) {
                while (*p == L' ' || *p == L'\t') p++;
                if (!*p) break;
                size_t wi = 0;
                int in_quotes = 0;
                while (*p) {
                    if (!in_quotes && (*p == L' ' || *p == L'\t')) break;
                    if (*p == L'\\') {
                        size_t bs = 0;
                        while (*p == L'\\') { bs++; p++; }
                        if (*p == L'"') {
                            for (size_t k = 0; k < bs / 2; k++) wbuf[wi++] = L'\\';
                            if (bs & 1u) {
                                wbuf[wi++] = L'"';
                                p++;
                            } else {
                                if (in_quotes && p[1] == L'"') {
                                    wbuf[wi++] = L'"';
                                    p += 2;
                                } else {
                                    in_quotes = !in_quotes;
                                    p++;
                                }
                            }
                        } else {
                            for (size_t k = 0; k < bs; k++) wbuf[wi++] = L'\\';
                        }
                    } else if (*p == L'"') {
                        if (in_quotes && p[1] == L'"') {
                            wbuf[wi++] = L'"';
                            p += 2;
                        } else {
                            in_quotes = !in_quotes;
                            p++;
                        }
                    } else {
                        wbuf[wi++] = *p++;
                    }
                }
                wbuf[wi] = L'\0';
                char *u8 = wide_to_utf8(wbuf);
                if (!u8) { ok = 0; break; }
                if (n == cap) {
                    cap *= 2;
                    char **na = (char **)realloc(argv, (size_t)cap * sizeof(char *));
                    if (!na) { free(u8); ok = 0; break; }
                    argv = na;
                }
                argv[n++] = u8;
            }
            free(wbuf);
            if (ok && n > 0) {
                *argc_out = n;
                return argv;
            }
            for (int i = 0; i < n; i++) free(argv[i]);
            free(argv);
        } else {
            free(argv);
            free(wbuf);
        }
    }
#endif
    char **copy = (char **)malloc((size_t)(fallback_argc > 0 ? fallback_argc : 1) * sizeof(char *));
    if (!copy) { *argc_out = 0; return NULL; }
    for (int i = 0; i < fallback_argc; i++) {
        size_t l = strlen(fallback_argv[i]) + 1;
        copy[i] = (char *)malloc(l);
        if (!copy[i]) {
            for (int j = 0; j < i; j++) free(copy[j]);
            free(copy);
            *argc_out = 0;
            return NULL;
        }
        memcpy(copy[i], fallback_argv[i], l);
    }
    *argc_out = fallback_argc;
    return copy;
}

void fmv_free_utf8_argv(int argc, char **argv)
{
    if (!argv) return;
    for (int i = 0; i < argc; i++) free(argv[i]);
    free(argv);
}

uint8_t *fmv_read_file_all(const char *utf8_path, size_t *len_out)
{
    if (len_out) *len_out = 0;
    FILE *fp = fmv_fopen(utf8_path, "rb");
    if (!fp) return NULL;
    if (fmv_fseek64(fp, 0, SEEK_END) != 0) { fclose(fp); return NULL; }
    int64_t sz = fmv_ftell64(fp);
    if (sz < 0 || sz > INT32_MAX || fmv_fseek64(fp, 0, SEEK_SET) != 0) { fclose(fp); return NULL; }
    uint8_t *buf = (uint8_t *)malloc((size_t)sz + 1);
    if (!buf) { fclose(fp); return NULL; }
    if (sz > 0 && fread(buf, 1, (size_t)sz, fp) != (size_t)sz) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[sz] = 0;
    fclose(fp);
    if (len_out) *len_out = (size_t)sz;
    return buf;
}

uint8_t *fmv_read_image_rgb(const char *utf8_path, int *w_out, int *h_out)
{
    size_t len = 0;
    uint8_t *raw = fmv_read_file_all(utf8_path, &len);
    if (!raw) return NULL;
    if (len > 0x7fffffffu) { free(raw); return NULL; }
    int w = 0, h = 0, comp = 0;
    uint8_t *rgb = stbi_load_from_memory(raw, (int)len, &w, &h, &comp, 3);
    free(raw);
    if (!rgb || w <= 0 || h <= 0) {
        stbi_image_free(rgb);
        return NULL;
    }
    *w_out = w;
    *h_out = h;
    return rgb;
}
