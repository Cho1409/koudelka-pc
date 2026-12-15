/* Koudelka PC - 60 fps character animation.
 *
 * Koudelka redraws the scene every VBlank (60 Hz) and already samples
 * character poses from a clock, interpolating between key frames. The clock
 * read, func_80041C18, rounds the VBlank counter down to an even number:
 *
 *   80041C3C addiu v0, v0, 0x4534
 *   80041C40 lw    v1, 12(v0)        ; VBlank counter (0x800A4540)
 *   80041C44 addiu v0, zero, -2      ; mask ~1
 *   80041C48 jr    ra
 *   80041C4C and   v0, v1, v0        ; time = counter & ~1
 *
 * so every pose is shown twice and characters move at 30 fps. This plugin
 * replaces the function natively with the same behaviour minus the mask: the
 * pose clock gets every VBlank and characters animate at 60 fps. Walking speed
 * and animation length are unchanged, because poses are computed from elapsed
 * time, not counted per frame. The function's other mode (manual clock,
 * running == 0: time += 2 per call) is kept as it is.
 *
 * Real-time cutscenes (MCF streams) and FMVs are recorded at their own rates
 * and are not affected. The feature is opt-in (launcher, Graphics page).
 * See docs/RE_NOTES.md, section 60 fps. */

#include "mod_plugins.h"
#include "cpu_state.h"

#include <stdint.h>
#include <stdio.h>

#define SA_PLUGIN_ID "slus-01051.smooth-animation"

enum {
    SA_FUNC = 0x80041C18u,          /* pose clock read */
    SA_MASK_SITE = 0x80041C44u,     /* addiu v0, zero, -2 */
    SA_MASK_WORD = 0x2402FFFEu,
    SA_ENTRY_WORD = 0x8C820000u,    /* lw v0, 0(a0) */
    SA_VBLANK_COUNTER = 0x800A4540u
};

static int s_state; /* 0 not checked yet, 1 on, -1 unknown code: run the original */

static int sa_clock(struct CPUState* cpu, uint32_t address)
{
    (void)address;
    if (s_state == 0) {
        /* Only for the code this was measured on (USA SLUS-01051 EXE, identical on
         * the four discs): the entry and the mask must still be the original words.
         * Checked on the first call, when the EXE is surely in RAM. */
        s_state = psx_mod_read_word(SA_FUNC) == SA_ENTRY_WORD &&
                  psx_mod_read_word(SA_MASK_SITE) == SA_MASK_WORD ? 1 : -1;
        fprintf(stdout, "koudelka smooth animation: %s\n",
                s_state > 0 ? "60 fps poses" : "unknown code, off");
        fflush(stdout);
    }
    if (s_state < 0) return 0;
    const uint32_t clock = cpu->gpr[4];             /* a0: {u32 running; u32 manual_time} */
    if (psx_mod_read_word(clock) == 0) {
        const uint32_t t = psx_mod_read_word(clock + 4u) + 2u;
        psx_mod_write_word(clock + 4u, t);
        cpu->gpr[2] = t;
        return 1;
    }
    const uint32_t counter = psx_mod_read_word(SA_VBLANK_COUNTER);
    cpu->gpr[3] = counter;                          /* v1, as the original leaves it */
    cpu->gpr[2] = counter;                          /* v0 = time, no longer & ~1 */
    return 1;
}

static void sa_activate(void)
{
    s_state = 0;
    (void)psx_mod_set_function_replacement(SA_FUNC, sa_clock);
}

PSX_MOD_CONSTRUCTOR(register_koudelka_smooth_animation)
{
    (void)psx_mod_register_activation_plugin(SA_PLUGIN_ID, sa_activate);
}
