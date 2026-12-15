/*
 * fmv.h - extração de filmes STR (MDEC v2) e empacotamento FMVHD003.
 */
#ifndef KD_FMV_H
#define KD_FMV_H

int fmv_valid_name(const char *name);
int fmv_extract_cmd(int argc, char **argv);
int fmv_pack_cmd(int argc, char **argv);

#endif
