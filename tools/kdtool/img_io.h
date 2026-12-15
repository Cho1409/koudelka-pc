/*
 * img_io.h - leitura/escrita de imagens (PNG/JPG) e helpers UTF-8 portáveis.
 */
#ifndef KD_IMG_IO_H
#define KD_IMG_IO_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Abertura de arquivo, criação recursiva de diretório e seek 64-bit com caminhos UTF-8. */
FILE    *fmv_fopen(const char *utf8_path, const char *mode);
int      fmv_file_exists(const char *utf8_path);
int      fmv_mkdir_p(const char *utf8_path);
int      fmv_fseek64(FILE *fp, int64_t offset, int whence);
int64_t  fmv_ftell64(FILE *fp);

/* Obtém argv em UTF-8 no Windows (GetCommandLineW) ou repassa no POSIX. */
char   **fmv_utf8_argv(int *argc_out, int fallback_argc, char **fallback_argv);
void     fmv_free_utf8_argv(int argc, char **argv);

/* Lê arquivo inteiro em memória (terminado com 0 extra não contado em *len_out). */
uint8_t *fmv_read_file_all(const char *utf8_path, size_t *len_out);

/* Lê PNG ou JPG como RGB 24-bit (w * h * 3 bytes). Liberar com free(). */
uint8_t *fmv_read_image_rgb(const char *utf8_path, int *w_out, int *h_out);

/* Escreve PNG RGB 24-bit (color_type 2, 8 bpc). Retorna 0 em sucesso. */
int      fmv_write_png_rgb(const char *utf8_path, int w, int h, const uint8_t *rgb);

/* Escreve JPEG baseline YCbCr 4:4:4 (qualidade 1..100). Retorna 0 em sucesso. */
int      fmv_write_jpg_rgb(const char *utf8_path, int w, int h, const uint8_t *rgb, int quality);

#endif
