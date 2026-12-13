/*
 * psxexe.h - cabeçalho do formato PS-X EXE e análise estática básica.
 */
#ifndef KD_PSXEXE_H
#define KD_PSXEXE_H

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

#define PSXEXE_HEADER_SIZE 0x800u

typedef struct psxexe {
    uint32_t pc0;        /* ponto de entrada                 */
    uint32_t gp0;        /* $gp inicial                      */
    uint32_t t_addr;     /* endereço de carga do .text       */
    uint32_t t_size;     /* tamanho do .text (+ .data)       */
    uint32_t d_addr, d_size;
    uint32_t b_addr, b_size;   /* .bss a zerar               */
    uint32_t s_addr, s_size;   /* pilha (base + tamanho)     */
    char     marker[64]; /* "Sony Computer Entertainment Inc. for North America area" */
    const uint8_t *text; /* ponteiro para os dados de .text  */
} psxexe;

/* Faz o parse de um buffer contendo um PS-X EXE completo. */
int  psxexe_parse(const uint8_t *buf, size_t len, psxexe *out);

/* Imprime cabeçalho e estatísticas de análise estática. */
void psxexe_report(const psxexe *e, FILE *out);

/* Lista alvos de JAL (candidatos a funções) em formato CSV: addr,refs */
void psxexe_dump_functions(const psxexe *e, FILE *out);

#endif
