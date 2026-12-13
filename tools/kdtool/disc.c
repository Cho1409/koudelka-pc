/*
 * disc.c - leitura de imagens de CD do PlayStation (BIN/ISO/CHD)
 */
#include "disc.h"

#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef KD_WITH_CHD
#include <libchdr/chd.h>
#endif

static const uint8_t k_sync[12] = {
    0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00
};

static int ends_with_ci(const char *s, const char *suf)
{
    size_t ls = strlen(s), lf = strlen(suf);
    if (lf > ls) return 0;
    for (size_t i = 0; i < lf; i++)
        if (tolower((unsigned char)s[ls - lf + i]) != tolower((unsigned char)suf[i]))
            return 0;
    return 1;
}

/* Extrai os dados de usuário de um setor raw de 2352 bytes. */
static int raw_to_user(const uint8_t *raw, uint8_t out[KD_SECTOR_USER])
{
    if (memcmp(raw, k_sync, sizeof k_sync) != 0)
        return -1;
    switch (raw[15]) {           /* byte de modo no cabeçalho */
    case 1:                      /* Mode1: dados em 16 */
        memcpy(out, raw + 16, KD_SECTOR_USER);
        return 0;
    case 2:                      /* Mode2/XA: subheader 8 bytes, dados em 24 */
        memcpy(out, raw + 24, KD_SECTOR_USER);
        return 0;
    default:
        return -1;
    }
}

int kd_disc_open(kd_disc *d, const char *path)
{
    memset(d, 0, sizeof *d);
    d->cached_hunk = -1;

    if (ends_with_ci(path, ".chd")) {
#ifdef KD_WITH_CHD
        chd_file *chd = NULL;
        chd_error err = chd_open(path, CHD_OPEN_READ, NULL, &chd);
        if (err != CHDERR_NONE) {
            fprintf(stderr, "chd_open falhou: %s\n", chd_error_string(err));
            return -1;
        }
        const chd_header *h = chd_get_header(chd);
        d->kind            = KD_DISC_CHD;
        d->chd             = chd;
        d->hunk_bytes      = h->hunkbytes;
        d->unit_bytes      = h->unitbytes;
        d->frames_per_hunk = h->hunkbytes / h->unitbytes;
        d->total_sectors   = (uint32_t)(h->logicalbytes / h->unitbytes);
        d->hunk            = (uint8_t *)malloc(h->hunkbytes);
        if (!d->hunk) { chd_close(chd); return -1; }
        return 0;
#else
        fprintf(stderr, "suporte a CHD não compilado (falta third_party/libchdr).\n"
                        "Converta para BIN/CUE com `chdman extractcd` ou adicione o submódulo.\n");
        return -1;
#endif
    }

    FILE *fp = fopen(path, "rb");
    if (!fp) { perror(path); return -1; }

    fseek(fp, 0, SEEK_END);
    long long sz = _ftelli64(fp);
    fseek(fp, 0, SEEK_SET);

    uint8_t head[12] = {0};
    if (fread(head, 1, sizeof head, fp) != sizeof head) { fclose(fp); return -1; }
    fseek(fp, 0, SEEK_SET);

    d->fp = fp;
    if (memcmp(head, k_sync, sizeof k_sync) == 0 && sz % KD_SECTOR_RAW == 0) {
        d->kind = KD_DISC_BIN;
        d->total_sectors = (uint32_t)(sz / KD_SECTOR_RAW);
    } else {
        d->kind = KD_DISC_ISO;
        d->total_sectors = (uint32_t)(sz / KD_SECTOR_USER);
    }
    return 0;
}

void kd_disc_close(kd_disc *d)
{
    if (d->fp) fclose(d->fp);
#ifdef KD_WITH_CHD
    if (d->chd) chd_close((chd_file *)d->chd);
#endif
    free(d->hunk);
    memset(d, 0, sizeof *d);
}

int kd_disc_read_sector(kd_disc *d, uint32_t lba, uint8_t out[KD_SECTOR_USER])
{
    if (lba >= d->total_sectors) return -1;

    switch (d->kind) {
    case KD_DISC_ISO:
        if (_fseeki64(d->fp, (long long)lba * KD_SECTOR_USER, SEEK_SET) != 0) return -1;
        return fread(out, 1, KD_SECTOR_USER, d->fp) == KD_SECTOR_USER ? 0 : -1;

    case KD_DISC_BIN: {
        uint8_t raw[KD_SECTOR_RAW];
        if (_fseeki64(d->fp, (long long)lba * KD_SECTOR_RAW, SEEK_SET) != 0) return -1;
        if (fread(raw, 1, KD_SECTOR_RAW, d->fp) != KD_SECTOR_RAW) return -1;
        return raw_to_user(raw, out);
    }

    case KD_DISC_CHD:
#ifdef KD_WITH_CHD
    {
        uint32_t hunk = lba / d->frames_per_hunk;
        uint32_t idx  = lba % d->frames_per_hunk;
        if ((int64_t)hunk != d->cached_hunk) {
            chd_error err = chd_read((chd_file *)d->chd, hunk, d->hunk);
            if (err != CHDERR_NONE) {
                fprintf(stderr, "chd_read(%u): %s\n", hunk, chd_error_string(err));
                return -1;
            }
            d->cached_hunk = hunk;
        }
        return raw_to_user(d->hunk + (size_t)idx * d->unit_bytes, out);
    }
#else
        return -1;
#endif
    }
    return -1;
}

int kd_disc_read(kd_disc *d, uint32_t lba, uint32_t size, uint8_t *out)
{
    uint8_t sec[KD_SECTOR_USER];
    while (size > 0) {
        if (kd_disc_read_sector(d, lba++, sec) != 0) return -1;
        uint32_t n = size < KD_SECTOR_USER ? size : KD_SECTOR_USER;
        memcpy(out, sec, n);
        out  += n;
        size -= n;
    }
    return 0;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int kd_iso_root(kd_disc *d, kd_dirent *root, char volume_id[33])
{
    uint8_t pvd[KD_SECTOR_USER];
    if (kd_disc_read_sector(d, 16, pvd) != 0) return -1;
    if (pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5) != 0) {
        fprintf(stderr, "Primary Volume Descriptor inválido no setor 16\n");
        return -1;
    }
    if (volume_id) {
        memcpy(volume_id, pvd + 40, 32);
        volume_id[32] = '\0';
        for (int i = 31; i >= 0 && volume_id[i] == ' '; i--) volume_id[i] = '\0';
    }
    const uint8_t *rec = pvd + 156;    /* registro do diretório raiz */
    memset(root, 0, sizeof *root);
    strcpy(root->name, "/");
    root->lba    = le32(rec + 2);
    root->size   = le32(rec + 10);
    root->is_dir = 1;
    return 0;
}

int kd_iso_list(kd_disc *d, uint32_t dir_lba, uint32_t dir_size, kd_dirent **out)
{
    uint32_t nsec = (dir_size + KD_SECTOR_USER - 1) / KD_SECTOR_USER;
    size_t cap = 32, n = 0;
    kd_dirent *v = (kd_dirent *)malloc(cap * sizeof *v);
    if (!v) return -1;

    uint8_t sec[KD_SECTOR_USER];
    for (uint32_t s = 0; s < nsec; s++) {
        if (kd_disc_read_sector(d, dir_lba + s, sec) != 0) { free(v); return -1; }
        uint32_t off = 0;
        while (off < KD_SECTOR_USER) {
            uint8_t len = sec[off];
            if (len == 0) break;               /* registros não cruzam setores */
            const uint8_t *r = sec + off;
            uint8_t nlen = r[32];
            const char *name = (const char *)(r + 33);
            /* pula "." (0x00) e ".." (0x01) */
            if (!(nlen == 1 && (name[0] == 0 || name[0] == 1))) {
                if (n == cap) {
                    cap *= 2;
                    kd_dirent *nv = (kd_dirent *)realloc(v, cap * sizeof *v);
                    if (!nv) { free(v); return -1; }
                    v = nv;
                }
                kd_dirent *e = &v[n++];
                memcpy(e->name, name, nlen);
                e->name[nlen] = '\0';
                e->lba    = le32(r + 2);
                e->size   = le32(r + 10);
                e->is_dir = (r[25] & 0x02) != 0;
            }
            off += len;
        }
    }
    *out = v;
    return (int)n;
}

/* Compara nome ISO ("FILE.EXT;1") com componente pedido (com ou sem ";1"). */
static int iso_name_eq(const char *iso, const char *want, size_t want_len)
{
    size_t il = strlen(iso);
    const char *semi = strchr(iso, ';');
    size_t base = semi ? (size_t)(semi - iso) : il;
    if (memchr(want, ';', want_len) == NULL) il = base;
    if (il != want_len) return 0;
    for (size_t i = 0; i < il; i++)
        if (toupper((unsigned char)iso[i]) != toupper((unsigned char)want[i]))
            return 0;
    return 1;
}

int kd_iso_find(kd_disc *d, const char *path, kd_dirent *out)
{
    kd_dirent cur;
    if (kd_iso_root(d, &cur, NULL) != 0) return -1;

    const char *p = path;
    while (*p == '/' || *p == '\\') p++;
    while (*p) {
        const char *end = p;
        while (*end && *end != '/' && *end != '\\') end++;
        size_t clen = (size_t)(end - p);

        if (!cur.is_dir) return -1;
        kd_dirent *list = NULL;
        int n = kd_iso_list(d, cur.lba, cur.size, &list);
        if (n < 0) return -1;
        int found = 0;
        for (int i = 0; i < n; i++) {
            if (iso_name_eq(list[i].name, p, clen)) { cur = list[i]; found = 1; break; }
        }
        free(list);
        if (!found) return -1;

        p = end;
        while (*p == '/' || *p == '\\') p++;
    }
    *out = cur;
    return 0;
}
