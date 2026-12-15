#include "bg.h"
#include "commands.h"
#include "disc.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <direct.h>

static int wide(wchar_t *dst, const char *s)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, dst, BG_PATH);
}

static int utf8(char *dst, const wchar_t *s)
{
    return WideCharToMultiByte(CP_UTF8, 0, s, -1, dst, BG_PATH, NULL, NULL);
}
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

FILE *bg_open(const char *path, const char *mode)
{
#ifdef _WIN32
    wchar_t w[BG_PATH];
    if (!wide(w, path)) { errno = EINVAL; return NULL; }
    return _wfopen(w, *mode == 'r' ? L"rb" : L"wb");
#else
    return fopen(path, mode);
#endif
}

int bg_join(char *dst, const char *dir, const char *name)
{
    int n = snprintf(dst, BG_PATH, "%s/%s", dir, name);
    return n < 0 || n >= BG_PATH ? -1 : 0;
}

int bg_mkdir(const char *dir)
{
    char path[BG_PATH];
    if (!*dir || strlen(dir) >= sizeof path) return -1;
    strcpy(path, dir);
    for (char *p = path + 1; ; p++) {
        char sep = *p;
        if (sep && sep != '/' && sep != '\\') continue;
        *p = 0;
#ifdef _WIN32
        wchar_t w[BG_PATH];
        if (!wide(w, path)) return -1;
        if (p[-1] != ':' && _wmkdir(w) && errno != EEXIST) return -1;
#else
        if (mkdir(path, 0777) && errno != EEXIST) return -1;
#endif
        if (!sep) return 0;
        *p = sep;
    }
}

/* Primeiro FILE do CUE de dados, relativo ao proprio CUE. */
static int cue_bin(const char *path, char *bin)
{
    FILE *f = bg_open(path, "rb");
    if (!f) return -1;
    char line[BG_PATH];
    int rc = -1;
    while (fgets(line, sizeof line, f)) {
        char *s = line;
        if (!strncmp(s, "\xef\xbb\xbf", 3)) s += 3;
        s += strspn(s, " \t");
        if (strncmp(s, "FILE", 4) && strncmp(s, "file", 4)) continue;
        s += 4;
        s += strspn(s, " \t");
        char *end;
        if (*s == '"') end = strchr(++s, '"');
        else end = strpbrk(s, " \t\r\n");
        if (!end || end == s) break;
        *end = 0;
        size_t base = 0;
        if (*s != '/' && *s != '\\' && s[1] != ':')
            for (size_t i = 0; path[i]; i++)
                if (path[i] == '/' || path[i] == '\\') base = i + 1;
        if (base + strlen(s) >= BG_PATH) break;
        memcpy(bin, path, base);
        strcpy(bin + base, s);
        rc = 0;
        break;
    }
    fclose(f);
    return rc;
}

int bg_disc_open(kd_disc *d, const char *path)
{
    char bin[BG_PATH];
    const char *ext = strrchr(path, '.');
    if (ext && strlen(ext) == 4 && strchr("cC", ext[1]) &&
        strchr("uU", ext[2]) && strchr("eE", ext[3])) {
        if (cue_bin(path, bin)) { fprintf(stderr, "CUE invalido: %s\n", path); return -1; }
        path = bin;
    }
#ifdef _WIN32
    if (ext && !_stricmp(ext, ".chd")) return kd_disc_open(d, path);
    /* kd_disc_open usa fopen ANSI. Os BIN do jogo sao setores raw. */
    memset(d, 0, sizeof *d);
    d->fp = bg_open(path, "rb");
    if (!d->fp) { perror(path); return -1; }
    if (fseek(d->fp, 0, SEEK_END)) { kd_disc_close(d); return -1; }
    long long size = _ftelli64(d->fp);
    if (size <= 0 || size % KD_SECTOR_RAW) { kd_disc_close(d); return -1; }
    d->kind = KD_DISC_BIN;
    d->total_sectors = (uint32_t)(size / KD_SECTOR_RAW);
    return 0;
#else
    return kd_disc_open(d, path);
#endif
}

typedef struct {
    const char *dir, *up, *out;
    int scale, count;
    long long skipped;
} Pack;

static int pack_one(Pack *pack, const char *name)
{
    char dir[BG_PATH], up[BG_PATH], path[BG_PATH];
    if (bg_join(dir, pack->dir, name) || bg_join(up, pack->up, name) ||
        bg_join(path, dir, "view.json")) return -1;
    FILE *f = bg_open(path, "rb");
    if (!f) return errno == ENOENT || errno == ENOTDIR ? 0 : -1;
    BgView *v = calloc(1, sizeof *v);
    int rc = v ? bg_load(f, dir, v) : -1;
    fclose(f);
    if (!rc) rc = bg_pack_view(v, dir, up, pack->out, pack->scale);
    if (v) free(v->tiles);
    free(v);
    if (rc < 0) { fprintf(stderr, "falha ao processar %s\n", dir); return -1; }
    pack->count++;
    pack->skipped += rc;
    return 0;
}

/* Vistas distintas podem compartilhar uploads. Para um mesmo nome de
 * arquivo vence a ultima vista em ordem lexicografica nas duas plataformas. */
typedef struct {
    size_t count, capacity;
    char **names;
} Views;

static int add_view(Views *v, const char *name)
{
    if (!strcmp(name, ".") || !strcmp(name, "..")) return 0;
    if (v->count == v->capacity) {
        size_t cap = v->capacity ? 2 * v->capacity : 64;
        char **names = realloc(v->names, cap * sizeof *names);
        if (!names) return -1;
        v->capacity = cap;
        v->names = names;
    }
    char *copy = malloc(strlen(name) + 1);
    if (!copy) return -1;
    v->names[v->count++] = strcpy(copy, name);
    return 0;
}

static int compare_names(const void *a, const void *b)
{
    return strcmp(*(char *const *)a, *(char *const *)b);
}

static int pack_all(Pack *pack)
{
    Views views = {0};
    if (bg_mkdir(pack->out)) return 1;
    int rc = 0;
#ifdef _WIN32
    char path[BG_PATH];
    wchar_t pattern[BG_PATH];
    WIN32_FIND_DATAW data;
    if (bg_join(path, pack->dir, "*") || !wide(pattern, path)) return 1;
    HANDLE h = FindFirstFileW(pattern, &data);
    if (h == INVALID_HANDLE_VALUE) return 1;
    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (!utf8(path, data.cFileName) || add_view(&views, path)) { rc = 1; break; }
    } while (FindNextFileW(h, &data));
    if (GetLastError() != ERROR_NO_MORE_FILES) rc = 1;
    FindClose(h);
#else
    DIR *d = opendir(pack->dir);
    if (!d) return 1;
    struct dirent *e;
    errno = 0;
    while ((e = readdir(d))) {
        if (add_view(&views, e->d_name)) { rc = 1; break; }
        errno = 0;
    }
    if (errno) rc = 1;
    closedir(d);
#endif
    if (views.count) qsort(views.names, views.count, sizeof *views.names, compare_names);
    for (size_t i = 0; i < views.count; i++) {
        if (!rc && pack_one(pack, views.names[i])) rc = 1;
        free(views.names[i]);
    }
    free(views.names);
    if (rc || !pack->count) { fprintf(stderr, "falha em %s\n", pack->dir); return 1; }
    printf("%d vistas, %lld tiles fora da tela\n", pack->count, pack->skipped);
    return 0;
}

int bg_command(int argc, char **argv)
{
#ifdef _WIN32
    int n;
    wchar_t **args = CommandLineToArgvW(GetCommandLineW(), &n);
    char paths[3][BG_PATH], *local[7];
    memcpy(local, argv, argc * sizeof *argv);
    argv = local;
    if (!args || n != argc) { LocalFree(args); return 1; }
    for (int i = 2; i < (argc == 4 ? 4 : 5); i++) {
        if (!utf8(paths[i-2], args[i])) { LocalFree(args); return 1; }
        argv[i] = paths[i-2];
    }
    LocalFree(args);
#endif
    if (argc == 4) return bg_extract(argv[2], argv[3]);
    char *end;
    long scale = strtol(argv[6], &end, 10);
    /* Uma composicao de 256x256 a 16x ocupa 64 MiB. */
    if (*end || scale < 1 || scale > 16) {
        fprintf(stderr, "escala esperada: 1 a 16\n");
        return 2;
    }
    Pack pack = {argv[2], argv[3], argv[4], (int)scale, 0, 0};
    return pack_all(&pack);
}
