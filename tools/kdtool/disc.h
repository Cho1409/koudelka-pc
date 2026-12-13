/*
 * disc.h - leitura de imagens de CD do PlayStation (BIN/ISO/CHD)
 * e navegação ISO9660 mínima.
 */
#ifndef KD_DISC_H
#define KD_DISC_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define KD_SECTOR_USER 2048u
#define KD_SECTOR_RAW  2352u

typedef enum {
    KD_DISC_ISO,   /* 2048 bytes/setor, só dados do usuário  */
    KD_DISC_BIN,   /* 2352 bytes/setor, raw (MODE2/2352)     */
    KD_DISC_CHD    /* MAME CHD v5 (requer libchdr)           */
} kd_disc_kind;

typedef struct kd_disc {
    kd_disc_kind kind;
    FILE        *fp;           /* ISO / BIN */
    void        *chd;          /* chd_file* */
    uint8_t     *hunk;         /* cache de 1 hunk do CHD */
    uint32_t     hunk_bytes;
    uint32_t     unit_bytes;   /* bytes por frame no CHD (2352+96) */
    uint32_t     frames_per_hunk;
    int64_t      cached_hunk;
    uint32_t     total_sectors;
} kd_disc;

/* Entrada de diretório ISO9660 */
typedef struct kd_dirent {
    char     name[256];
    uint32_t lba;
    uint32_t size;
    int      is_dir;
} kd_dirent;

int  kd_disc_open(kd_disc *d, const char *path);
void kd_disc_close(kd_disc *d);

/* Lê os 2048 bytes de dados do usuário do setor `lba` (Mode1 ou Mode2/Form1). */
int  kd_disc_read_sector(kd_disc *d, uint32_t lba, uint8_t out[KD_SECTOR_USER]);

/* Lê `size` bytes começando no setor `lba` para `out`. */
int  kd_disc_read(kd_disc *d, uint32_t lba, uint32_t size, uint8_t *out);

/* Lista um diretório. Retorna nº de entradas (aloca *out; liberar com free). */
int  kd_iso_list(kd_disc *d, uint32_t dir_lba, uint32_t dir_size, kd_dirent **out);

/* Localiza um caminho tipo "/DIR/FILE.EXT;1" (o ";1" é opcional). */
int  kd_iso_find(kd_disc *d, const char *path, kd_dirent *out);

/* Diretório raiz a partir do Primary Volume Descriptor. */
int  kd_iso_root(kd_disc *d, kd_dirent *root, char volume_id[33]);

#endif
