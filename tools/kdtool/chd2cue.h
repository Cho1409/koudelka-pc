#ifndef KD_CHD2CUE_H
#define KD_CHD2CUE_H

/* Converte um CHD de CD em .cue + .bin(s) ao lado do .cue. 0 = sucesso. */
int kd_chd_to_cue(const char *chd_path, const char *cue_path);

#endif
