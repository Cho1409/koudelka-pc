/*
 * kdtool - utilitÃ¡rio de anÃ¡lise para o projeto de recompilaÃ§Ã£o de Koudelka.
 *
 *   kdtool info    <disco>                    volume, SYSTEM.CNF e raiz
 *   kdtool ls      <disco> [caminho]          lista um diretÃ³rio (recursivo com -r)
 *   kdtool extract <disco> <caminho> <saida>  extrai um arquivo do ISO9660
 *   kdtool dump    <disco> <dir_saida>        extrai todo o sistema de arquivos
 *   kdtool exe     <arquivo.exe>              analisa um PS-X EXE
 *   kdtool funcs   <arquivo.exe>              CSV de candidatos a funÃ§Ã£o
 *
 * <disco> pode ser .bin (2352), .iso (2048) ou .chd (com libchdr).
 * Nada extraÃ­do aqui deve ser versionado (ver .gitignore).
 */
#include "disc.h"
#include "psxexe.h"
#include "chd2cue.h"
#include "fmv.h"

#include <stdlib.h>
#include <string.h>
#include "commands.h"

static uint8_t *read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return NULL; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = (uint8_t *)malloc(n > 0 ? (size_t)n : 1);
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    *len = (size_t)n;
    return buf;
}

static int write_file(const char *path, const uint8_t *buf, size_t len)
{
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); return -1; }
    int ok = fwrite(buf, 1, len, f) == len;
    fclose(f);
    return ok ? 0 : -1;
}

static void strip_version(char *name)
{
    char *semi = strchr(name, ';');
    if (semi) *semi = '\0';
}

static int extract_entry(kd_disc *d, const kd_dirent *e, const char *out)
{
    uint8_t *buf = (uint8_t *)malloc(e->size ? e->size : 1);
    if (!buf) return -1;
    int rc = kd_disc_read(d, e->lba, e->size, buf);
    if (rc == 0) rc = write_file(out, buf, e->size);
    free(buf);
    return rc;
}

static void list_dir(kd_disc *d, const kd_dirent *dir, const char *prefix, int recursive,
                     const char *dump_to)
{
    kd_dirent *list = NULL;
    int n = kd_iso_list(d, dir->lba, dir->size, &list);
    for (int i = 0; i < n; i++) {
        char name[256];
        strcpy(name, list[i].name);
        strip_version(name);
        char path[1024];
        snprintf(path, sizeof path, "%s/%s", prefix, name);

        if (dump_to) {
            char host[1200];
            snprintf(host, sizeof host, "%s%s", dump_to, path);
            if (list[i].is_dir) _mkdir(host);
            else if (extract_entry(d, &list[i], host) != 0)
                fprintf(stderr, "falha ao extrair %s\n", path);
        }
        printf("%s %8u  lba %6u  %s\n", list[i].is_dir ? "d" : "-",
               list[i].size, list[i].lba, path);
        if (recursive && list[i].is_dir)
            list_dir(d, &list[i], path, recursive, dump_to);
    }
    free(list);
}

static int cmd_info(const char *disc)
{
    kd_disc d;
    if (kd_disc_open(&d, disc) != 0) return 1;
    static const char *kinds[] = { "ISO (2048)", "BIN (2352)", "CHD" };
    printf("imagem   : %s\n", kinds[d.kind]);
    printf("setores  : %u\n", d.total_sectors);

    kd_dirent root, cnf;
    char vol[33];
    if (kd_iso_root(&d, &root, vol) != 0) { kd_disc_close(&d); return 1; }
    printf("volume   : %s\n\n", vol);

    if (kd_iso_find(&d, "SYSTEM.CNF", &cnf) == 0) {
        char *txt = (char *)calloc(1, cnf.size + 1);
        kd_disc_read(&d, cnf.lba, cnf.size, (uint8_t *)txt);
        printf("SYSTEM.CNF:\n%s\n", txt);
        free(txt);
    } else {
        printf("SYSTEM.CNF nÃ£o encontrado\n");
    }
    list_dir(&d, &root, "", 0, NULL);
    kd_disc_close(&d);
    return 0;
}

static int cmd_ls(const char *disc, const char *path, int recursive)
{
    kd_disc d;
    if (kd_disc_open(&d, disc) != 0) return 1;
    kd_dirent dir;
    int rc = path ? kd_iso_find(&d, path, &dir) : kd_iso_root(&d, &dir, NULL);
    if (rc != 0 || !dir.is_dir) { fprintf(stderr, "diretÃ³rio nÃ£o encontrado\n"); kd_disc_close(&d); return 1; }
    list_dir(&d, &dir, path ? path : "", recursive, NULL);
    kd_disc_close(&d);
    return 0;
}

static int cmd_extract(const char *disc, const char *path, const char *out)
{
    kd_disc d;
    if (kd_disc_open(&d, disc) != 0) return 1;
    kd_dirent e;
    if (kd_iso_find(&d, path, &e) != 0 || e.is_dir) {
        fprintf(stderr, "arquivo nÃ£o encontrado: %s\n", path);
        kd_disc_close(&d);
        return 1;
    }
    int rc = extract_entry(&d, &e, out);
    if (rc == 0) printf("%s -> %s (%u bytes)\n", path, out, e.size);
    kd_disc_close(&d);
    return rc ? 1 : 0;
}

static int cmd_dump(const char *disc, const char *outdir)
{
    kd_disc d;
    if (kd_disc_open(&d, disc) != 0) return 1;
    kd_dirent root;
    if (kd_iso_root(&d, &root, NULL) != 0) { kd_disc_close(&d); return 1; }
    _mkdir(outdir);
    list_dir(&d, &root, "", 1, outdir);
    kd_disc_close(&d);
    return 0;
}

static int cmd_exe(const char *path, int funcs)
{
    size_t len = 0;
    uint8_t *buf = read_file(path, &len);
    if (!buf) return 1;
    psxexe e;
    if (psxexe_parse(buf, len, &e) != 0) {
        fprintf(stderr, "%s nÃ£o Ã© um PS-X EXE vÃ¡lido\n", path);
        free(buf);
        return 1;
    }
    if (funcs) psxexe_dump_functions(&e, stdout);
    else       psxexe_report(&e, stdout);
    free(buf);
    return 0;
}

static void usage(void)
{
    fputs("uso:\n"
          "  kdtool info    <disco>\n"
          "  kdtool ls      <disco> [caminho] [-r]\n"
          "  kdtool extract <disco> <caminho> <saida>\n"
          "  kdtool dump    <disco> <dir_saida>\n"
          "  kdtool exe     <arquivo.exe>\n"
          "  kdtool funcs   <arquivo.exe>\n"
          "  kdtool bg-extract <disco.cue|bin|chd> <dir_saida>\n"
          "  kdtool bg-pack <extraido> <ampliado> <replacements> --scale N (1-16)\n"
          "  kdtool tocue   <disco.chd> <saida.cue>\n"
          "  kdtool fmv-extract <disco.cue|bin> <dir_saida> [--movie NOME]\n"
          "      [--deblock 0-3 (1)] [--chroma smooth|nearest] [--raw]\n"
          "  kdtool fmv-pack    <dir_extracao> <dir_frames_hd> <raiz_fmv_hd> [--sub N] [--lba-offset S] [--lba-delay D] [--quality Q]\n"
          "                     dir_frames_hd: PNG ou JPG 000000.{png,jpg}.. (base 0, source*sub+k)\n", stderr);
}

int main(int argc, char **argv)
{
    if (argc < 3) { usage(); return 2; }
    const char *cmd = argv[1];

    if ((!strcmp(cmd, "bg-extract") && argc == 4) ||
        (!strcmp(cmd, "bg-pack") && argc == 7 && !strcmp(argv[5], "--scale")))
        return bg_command(argc, argv);
    if (!strcmp(cmd, "info"))    return cmd_info(argv[2]);
    if (!strcmp(cmd, "ls")) {
        int rec = 0; const char *path = NULL;
        for (int i = 3; i < argc; i++) {
            if (!strcmp(argv[i], "-r")) rec = 1; else path = argv[i];
        }
        return cmd_ls(argv[2], path, rec);
    }
    if (!strcmp(cmd, "extract") && argc >= 5) return cmd_extract(argv[2], argv[3], argv[4]);
    if (!strcmp(cmd, "dump") && argc >= 4)    return cmd_dump(argv[2], argv[3]);
    if (!strcmp(cmd, "exe"))   return cmd_exe(argv[2], 0);
    if (!strcmp(cmd, "funcs")) return cmd_exe(argv[2], 1);
#ifdef KD_WITH_CHD
    if (!strcmp(cmd, "tocue") && argc >= 4) return kd_chd_to_cue(argv[2], argv[3]) ? 1 : 0;
#endif
    if (!strcmp(cmd, "fmv-extract")) return fmv_extract_cmd(argc, argv);
    if (!strcmp(cmd, "fmv-pack"))    return fmv_pack_cmd(argc, argv);

    usage();
    return 2;
}
