/*
 * chd2cue.c - converte um CHD de CD em BIN/CUE (uma .bin por trilha).
 *
 * O psxrecomp sonda o disco a partir de um .cue no estilo Redump; as imagens
 * do usuário estão em CHD. Seguimos o layout do chdman:
 *  - cada frame do CHD tem 2352 bytes de dados + 96 de subcanal;
 *  - cada trilha é preenchida até múltiplo de 4 frames;
 *  - trilhas de áudio estão em big-endian dentro do CHD (invertemos);
 *  - PGTYPE começando com 'V' indica pregap presente nos dados.
 */
#ifdef KD_WITH_CHD

#include "chd2cue.h"

#include <libchdr/chd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CD_FRAME 2352u
#define MAX_TRACKS 99

typedef struct {
    int      num;
    char     type[32];
    char     pgtype[32];
    uint32_t frames, pregap, postgap;
} track_info;

static int read_tracks(chd_file *chd, track_info *t, int *count)
{
    char meta[512];
    int n = 0;
    for (int idx = 0; idx < MAX_TRACKS; idx++) {
        uint32_t len = 0, tag = 0;
        uint8_t flags = 0;
        memset(meta, 0, sizeof meta);
        if (chd_get_metadata(chd, CDROM_TRACK_METADATA2_TAG, idx, meta, sizeof meta - 1,
                             &len, &tag, &flags) == CHDERR_NONE) {
            char subtype[32], pgsub[32];
            track_info *ti = &t[n];
            memset(ti, 0, sizeof *ti);
            if (sscanf(meta, CDROM_TRACK_METADATA2_FORMAT, &ti->num, ti->type, subtype,
                       &ti->frames, &ti->pregap, ti->pgtype, pgsub, &ti->postgap) != 8)
                return -1;
            n++;
        } else if (chd_get_metadata(chd, CDROM_TRACK_METADATA_TAG, idx, meta, sizeof meta - 1,
                                    &len, &tag, &flags) == CHDERR_NONE) {
            char subtype[32];
            track_info *ti = &t[n];
            memset(ti, 0, sizeof *ti);
            if (sscanf(meta, CDROM_TRACK_METADATA_FORMAT, &ti->num, ti->type, subtype,
                       &ti->frames) != 4)
                return -1;
            n++;
        } else {
            break;
        }
    }
    *count = n;
    return n > 0 ? 0 : -1;
}

static const char *cue_mode(const char *type)
{
    if (!strcmp(type, "AUDIO"))      return "AUDIO";
    if (!strcmp(type, "MODE1_RAW"))  return "MODE1/2352";
    if (!strcmp(type, "MODE2_RAW"))  return "MODE2/2352";
    return NULL; /* modos "cooked" não são esperados em discos de PS1 */
}

static void msf(uint32_t frames, char out[16])
{
    snprintf(out, 16, "%02u:%02u:%02u", frames / (75 * 60), (frames / 75) % 60, frames % 75);
}

int kd_chd_to_cue(const char *chd_path, const char *cue_path)
{
    chd_file *chd = NULL;
    chd_error err = chd_open(chd_path, CHD_OPEN_READ, NULL, &chd);
    if (err != CHDERR_NONE) {
        fprintf(stderr, "chd_open: %s\n", chd_error_string(err));
        return -1;
    }
    const chd_header *h = chd_get_header(chd);
    uint32_t unit = h->unitbytes, fph = h->hunkbytes / h->unitbytes;

    track_info tracks[MAX_TRACKS];
    int ntracks = 0;
    if (read_tracks(chd, tracks, &ntracks) != 0) {
        fprintf(stderr, "metadados de trilha ausentes ou inválidos\n");
        chd_close(chd);
        return -1;
    }

    /* base do nome: caminho do .cue sem extensão */
    char base[1024];
    snprintf(base, sizeof base, "%s", cue_path);
    char *dot = strrchr(base, '.');
    if (dot) *dot = '\0';
    const char *base_name = base;
    for (const char *p = base; *p; p++)
        if (*p == '/' || *p == '\\') base_name = p + 1;

    FILE *cue = fopen(cue_path, "w");
    if (!cue) { perror(cue_path); chd_close(chd); return -1; }

    uint8_t *hunk = (uint8_t *)malloc(h->hunkbytes);
    int64_t cached = -1;
    uint32_t chd_frame = 0;
    int rc = 0;

    for (int i = 0; i < ntracks && rc == 0; i++) {
        track_info *t = &tracks[i];
        const char *mode = cue_mode(t->type);
        if (!mode) { fprintf(stderr, "tipo de trilha não suportado: %s\n", t->type); rc = -1; break; }

        char bin_path[1100], bin_name[512];
        if (ntracks == 1) {
            snprintf(bin_path, sizeof bin_path, "%s.bin", base);
            snprintf(bin_name, sizeof bin_name, "%s.bin", base_name);
        } else {
            snprintf(bin_path, sizeof bin_path, "%s (Track %d).bin", base, t->num);
            snprintf(bin_name, sizeof bin_name, "%s (Track %d).bin", base_name, t->num);
        }
        FILE *bin = fopen(bin_path, "wb");
        if (!bin) { perror(bin_path); rc = -1; break; }

        int audio = !strcmp(t->type, "AUDIO");
        for (uint32_t f = 0; f < t->frames; f++) {
            uint32_t abs = chd_frame + f;
            uint32_t hn = abs / fph;
            if ((int64_t)hn != cached) {
                err = chd_read(chd, hn, hunk);
                if (err != CHDERR_NONE) {
                    fprintf(stderr, "chd_read(%u): %s\n", hn, chd_error_string(err));
                    rc = -1;
                    break;
                }
                cached = hn;
            }
            uint8_t frame[CD_FRAME];
            memcpy(frame, hunk + (size_t)(abs % fph) * unit, CD_FRAME);
            if (audio)
                for (uint32_t b = 0; b < CD_FRAME; b += 2) {
                    uint8_t tmp = frame[b]; frame[b] = frame[b + 1]; frame[b + 1] = tmp;
                }
            if (fwrite(frame, 1, CD_FRAME, bin) != CD_FRAME) { rc = -1; break; }
        }
        fclose(bin);

        fprintf(cue, "FILE \"%s\" BINARY\n", bin_name);
        fprintf(cue, "  TRACK %02d %s\n", t->num, mode);
        char m[16];
        int pregap_in_data = t->pgtype[0] == 'V' && t->pregap > 0;
        if (pregap_in_data) {
            fprintf(cue, "    INDEX 00 00:00:00\n");
            msf(t->pregap, m);
            fprintf(cue, "    INDEX 01 %s\n", m);
        } else {
            if (t->pregap > 0) { msf(t->pregap, m); fprintf(cue, "    PREGAP %s\n", m); }
            fprintf(cue, "    INDEX 01 00:00:00\n");
        }
        if (t->postgap > 0) { msf(t->postgap, m); fprintf(cue, "    POSTGAP %s\n", m); }

        printf("trilha %02d %-10s %6u frames -> %s\n", t->num, t->type, t->frames, bin_name);
        chd_frame += (t->frames + 3) & ~3u;   /* preenchimento a 4 frames */
    }

    free(hunk);
    fclose(cue);
    chd_close(chd);
    return rc;
}

#endif /* KD_WITH_CHD */
