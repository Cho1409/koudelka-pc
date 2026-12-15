/*
 * mdec_v2.h - decodificador do bitstream STR v2 (MDEC PS1, 24-bit RGB).
 */
#ifndef KD_MDEC_V2_H
#define KD_MDEC_V2_H

#include <stddef.h>
#include <stdint.h>

typedef struct mdec_stats {
    uint32_t macroblocks;
    uint32_t bits_used;
    uint32_t bits_total;
    uint32_t k_overflows; /* coeficientes AC descartados com k >= 64 antes do EOB */
} mdec_stats;

/* Decodifica um quadro STR v2 completo (começando pelo cabeçalho de 8 bytes).
 * `rgb_out` deve ter espaço para width * height * 3 bytes.
 * Retorna 0 em sucesso, -1 em erro (e preenche *stats se não for NULL). */
int mdec_decode_v2(const uint8_t *frame_data, size_t frame_size,
                      int width, int height, uint8_t *rgb_out,
                      mdec_stats *stats);

#endif
