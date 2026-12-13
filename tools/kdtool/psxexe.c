/*
 * psxexe.c - parse do PS-X EXE e varredura estática de instruções MIPS R3000A.
 *
 * O objetivo aqui não é desmontar o jogo inteiro (isso é trabalho do
 * recompilador), e sim produzir um "mapa" inicial: limites do código,
 * candidatos a função (alvos de JAL), saltos indiretos que precisarão de
 * tratamento (jump tables), chamadas à BIOS e uso do GTE.
 */
#include "psxexe.h"

#include <stdlib.h>
#include <string.h>

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

int psxexe_parse(const uint8_t *buf, size_t len, psxexe *e)
{
    memset(e, 0, sizeof *e);
    if (len < PSXEXE_HEADER_SIZE || memcmp(buf, "PS-X EXE", 8) != 0)
        return -1;

    e->pc0    = le32(buf + 0x10);
    e->gp0    = le32(buf + 0x14);
    e->t_addr = le32(buf + 0x18);
    e->t_size = le32(buf + 0x1C);
    e->d_addr = le32(buf + 0x20);
    e->d_size = le32(buf + 0x24);
    e->b_addr = le32(buf + 0x28);
    e->b_size = le32(buf + 0x2C);
    e->s_addr = le32(buf + 0x30);
    e->s_size = le32(buf + 0x34);

    size_t m = 0;
    for (; m < sizeof e->marker - 1 && buf[0x4C + m] >= 0x20 && buf[0x4C + m] < 0x7F; m++)
        e->marker[m] = (char)buf[0x4C + m];
    e->marker[m] = '\0';

    if ((size_t)e->t_size > len - PSXEXE_HEADER_SIZE)
        return -1;
    e->text = buf + PSXEXE_HEADER_SIZE;
    return 0;
}

/* ---- decodificação mínima ------------------------------------------- */
#define OP(i)     ((i) >> 26)
#define RS(i)     (((i) >> 21) & 31)
#define RT(i)     (((i) >> 16) & 31)
#define RD(i)     (((i) >> 11) & 31)
#define FUNCT(i)  ((i) & 63)
#define IMM(i)    ((i) & 0xFFFF)
#define TARGET(i) ((i) & 0x03FFFFFF)

typedef struct { uint32_t addr, refs; } fn_ref;

static int cmp_u32(const void *a, const void *b)
{
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return (x > y) - (x < y);
}

/* Coleta alvos de JAL ordenados e únicos, com contagem de referências. */
static fn_ref *collect_jal_targets(const psxexe *e, size_t *count)
{
    size_t n = e->t_size / 4, k = 0;
    uint32_t *t = (uint32_t *)malloc((n ? n : 1) * sizeof *t);
    if (!t) { *count = 0; return NULL; }

    uint32_t lo = e->t_addr, hi = e->t_addr + e->t_size;
    for (size_t i = 0; i < n; i++) {
        uint32_t ins = le32(e->text + i * 4);
        if (OP(ins) == 0x03) {                      /* JAL */
            uint32_t pc  = e->t_addr + (uint32_t)i * 4;
            uint32_t dst = ((pc + 4) & 0xF0000000u) | (TARGET(ins) << 2);
            if (dst >= lo && dst < hi) t[k++] = dst;
        }
    }
    qsort(t, k, sizeof *t, cmp_u32);

    fn_ref *out = (fn_ref *)malloc((k ? k : 1) * sizeof *out);
    size_t u = 0;
    for (size_t i = 0; out && i < k; i++) {
        if (u && out[u - 1].addr == t[i]) out[u - 1].refs++;
        else { out[u].addr = t[i]; out[u].refs = 1; u++; }
    }
    free(t);
    *count = u;
    return out;
}

void psxexe_report(const psxexe *e, FILE *o)
{
    fprintf(o, "PS-X EXE\n");
    fprintf(o, "  marcador  : %s\n", e->marker);
    fprintf(o, "  pc0       : 0x%08X\n", e->pc0);
    fprintf(o, "  gp0       : 0x%08X\n", e->gp0);
    fprintf(o, "  text      : 0x%08X .. 0x%08X (%u bytes)\n",
            e->t_addr, e->t_addr + e->t_size, e->t_size);
    fprintf(o, "  bss       : 0x%08X (%u bytes)\n", e->b_addr, e->b_size);
    fprintf(o, "  stack     : 0x%08X (%u bytes)\n", e->s_addr, e->s_size);

    size_t n = e->t_size / 4;
    size_t jal = 0, jr_ra = 0, jr_other = 0, jalr = 0, syscall = 0, brk = 0;
    size_t gte_cmd = 0, gte_mov = 0, lwc2 = 0, swc2 = 0;
    size_t bios_a0 = 0, bios_b0 = 0, bios_c0 = 0;

    for (size_t i = 0; i < n; i++) {
        uint32_t ins = le32(e->text + i * 4);
        switch (OP(ins)) {
        case 0x00:
            switch (FUNCT(ins)) {
            case 0x08: /* JR */
                if (RS(ins) == 31) jr_ra++;
                else {
                    jr_other++;
                    /* Padrão de chamada à BIOS:  addiu tX,zero,0xA0/B0/C0 ; jr tX ; addiu t1,zero,N */
                    if (i > 0) {
                        uint32_t p = le32(e->text + (i - 1) * 4);
                        if (OP(p) == 0x09 && RS(p) == 0 && RT(p) == RS(ins)) {
                            if (IMM(p) == 0xA0) bios_a0++;
                            else if (IMM(p) == 0xB0) bios_b0++;
                            else if (IMM(p) == 0xC0) bios_c0++;
                        }
                    }
                }
                break;
            case 0x09: jalr++;    break;
            case 0x0C: syscall++; break;
            case 0x0D: brk++;     break;
            }
            break;
        case 0x03: jal++; break;
        case 0x12: /* COP2 */
            if (ins & (1u << 25)) gte_cmd++; else gte_mov++;
            break;
        case 0x32: lwc2++; break;
        case 0x3A: swc2++; break;
        }
    }

    size_t nfn = 0;
    fn_ref *fns = collect_jal_targets(e, &nfn);
    free(fns);

    fprintf(o, "\nVarredura estática (%zu instruções)\n", n);
    fprintf(o, "  JAL                 : %zu  (%zu alvos únicos = candidatos a função)\n", jal, nfn);
    fprintf(o, "  JR $ra (retornos)   : %zu\n", jr_ra);
    fprintf(o, "  JR reg (indiretos)  : %zu  <- jump tables / stubs de BIOS\n", jr_other);
    fprintf(o, "  JALR (call indireta): %zu  <- ponteiros de função\n", jalr);
    fprintf(o, "  stubs BIOS A0/B0/C0 : %zu / %zu / %zu\n", bios_a0, bios_b0, bios_c0);
    fprintf(o, "  SYSCALL / BREAK     : %zu / %zu\n", syscall, brk);
    fprintf(o, "  GTE cmd / mov       : %zu / %zu\n", gte_cmd, gte_mov);
    fprintf(o, "  LWC2 / SWC2         : %zu / %zu\n", lwc2, swc2);
}

void psxexe_dump_functions(const psxexe *e, FILE *o)
{
    size_t nfn = 0;
    fn_ref *fns = collect_jal_targets(e, &nfn);
    fprintf(o, "addr,refs\n");
    if (e->pc0 >= e->t_addr && e->pc0 < e->t_addr + e->t_size)
        fprintf(o, "0x%08X,0\n", e->pc0); /* entrada, mesmo sem JAL */
    for (size_t i = 0; fns && i < nfn; i++)
        if (fns[i].addr != e->pc0)
            fprintf(o, "0x%08X,%u\n", fns[i].addr, fns[i].refs);
    free(fns);
}
