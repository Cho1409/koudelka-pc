/* Koudelka PC - 60 fps character animation.
 *
 * Koudelka redraws the scene every VBlank (60 Hz) and already samples
 * character poses from a clock, interpolating between key frames. The clock
 * read, func_80041C18, rounds the VBlank counter down to an even number:
 *
 *   80041C3C addiu v0, v0, 0x4534
 *   80041C40 lw    v1, 12(v0)        ; VBlank counter (0x800A4540)  [USA addresses]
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
#include "koudelka_region.h"

#include <stdint.h>
#include <stdio.h>

#define SA_PLUGIN_ID "slus-01051.smooth-animation"

/* Offsets inside the pose clock; its address and the VBlank counter's move
 * per release (koudelka_region.h). The PAL releases (Europe, France, Germany,
 * Italy, Spain) scale the 50 Hz counter to the 60 Hz timeline:
 * time = (counter & ~1) * 6 / 5, with the mask in v1 instead of v0. */
enum {
    SA_MASK_OFFSET = 0x2Cu,         /* addiu v0, zero, -2 (PAL: addiu v1, zero, -2) */
    SA_MASK_WORD = 0x2402FFFEu,
    SA_MASK_WORD_PAL = 0x2403FFFEu,
    SA_ENTRY_WORD = 0x8C820000u     /* lw v0, 0(a0) */
};

static int s_state; /* 0 not checked yet, 1 NTSC clock, 2 PAL clock, -1 unknown code */

static int sa_clock(struct CPUState* cpu, uint32_t address)
{
    /* Every release's pose clock is registered: a call at another release's
     * address is some other code here, so run it untouched. */
    const KoudelkaRegion *r = koudelka_region();
    if (!r || (address & 0x1FFFFFFFu) != (r->pose_clock & 0x1FFFFFFFu)) return 0;
    if (s_state == 0) {
        /* Only for the code this was measured on: the original entry and mask
         * words. Checked on the first call, when the EXE is surely in RAM. */
        const uint32_t mask = psx_mod_read_word(r->pose_clock + SA_MASK_OFFSET);
        s_state = psx_mod_read_word(r->pose_clock) != SA_ENTRY_WORD ? -1
                  : mask == SA_MASK_WORD ? 1 : mask == SA_MASK_WORD_PAL ? 2 : -1;
        fprintf(stdout, "koudelka smooth animation: %s %s release\n",
                s_state == 1 ? "60 fps poses on the" : s_state == 2 ? "50 fps poses (every VBlank) on the"
                                                                    : "unknown code, off on the", r->id);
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
    const uint32_t counter = psx_mod_read_word(r->vblank_counter);
    if (s_state == 2) {
        /* PAL: same scale to the 60 Hz timeline, without the mask. The
         * original leaves v1 = mask (-2); its other temporaries are dead. */
        cpu->gpr[3] = 0xFFFFFFFEu;
        cpu->gpr[2] = counter * 6u / 5u;
        return 1;
    }
    cpu->gpr[3] = counter;                          /* v1, as the original leaves it */
    cpu->gpr[2] = counter;                          /* v0 = time, no longer & ~1 */
    return 1;
}

static void sa_activate(void)
{
    s_state = 0;
    /* Every release's pose clock: only the built one is listed in game.toml
     * (mod_function_entry_funcs), and the callback checks the code. */
    for (int i = 0; i < KOUDELKA_REGIONS; ++i)
        (void)psx_mod_set_function_replacement(k_koudelka_regions[i].pose_clock, sa_clock);
}

PSX_MOD_CONSTRUCTOR(register_koudelka_smooth_animation)
{
    (void)psx_mod_register_activation_plugin(SA_PLUGIN_ID, sa_activate);
}
