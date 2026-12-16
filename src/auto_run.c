/* Koudelka PC - auto-run.
 *
 * In exploration the player's character walks, and runs while the run button
 * (Triangle; Cross in the Japanese release) is held. With this option on it is
 * the other way round: the character runs, and holding the button walks.
 *
 * Two handlers in the boot EXE read the pad while the player has control, one
 * per movement mode (USA addresses):
 *
 *   80072634 walking (mode 4): run button held     -> mode 3
 *   800727DC running (mode 3): run button released -> mode 4
 *
 * Both load the held buttons (active low) and invert them:
 *
 *   lhu v0, 26(a1) ; nop ; nor v0, zero, v0
 *
 * The plugin changes the run button's bit in v0 right before that NOR, so only
 * these two handlers see it: menus, battles and events keep the real pad.
 *
 * The running handler looks at nothing but the run button and the D-pad.
 * Examine and the field menu are handled only while walking, so a plain
 * inversion would lose those buttons. The bit therefore asks for running only
 * while a direction is held and neither of those two buttons is; otherwise the
 * character goes back to the walking handler, which acts on them.
 *
 * The feature is opt-in (launcher, Controls page). See docs/RE_NOTES.md,
 * section Auto-run. */

#include "mod_plugins.h"
#include "cpu_state.h"
#include "koudelka_region.h"

#include <stdint.h>
#include <stdio.h>

#define AR_PLUGIN_ID "slus-01051.auto-run"
#define AR_NOR_WORD 0x00021027u /* nor v0, zero, v0 */

/* The game's own button bits (after its button mapping), not the raw pad's. */
enum {
    AR_DPAD = 0x00F0u,
    AR_MENU_OR_EXAMINE = 0x3000u,
    AR_RUN = 0x4000u
};

static void ar_held_buttons(struct CPUState *cpu, uint32_t address)
{
    /* Every release's sites are registered: the same word at another
     * release's address is some other code here. */
    const KoudelkaRegion *r = koudelka_region();
    const uint32_t site = address & 0x1FFFFFFFu;
    if (!r || (site != (r->walk_pad_nor & 0x1FFFFFFFu) && site != (r->run_pad_nor & 0x1FFFFFFFu)))
        return;
    const uint32_t held = ~cpu->gpr[2];
    const int run = (held & AR_DPAD) && !(held & (AR_RUN | AR_MENU_OR_EXAMINE));
    if (run) cpu->gpr[2] &= ~(uint32_t)AR_RUN; /* active low: pressed */
    else cpu->gpr[2] |= AR_RUN;
}

static void ar_activate(void)
{
    fprintf(stdout, "koudelka auto-run: on\n");
    fflush(stdout);
}

PSX_MOD_CONSTRUCTOR(register_koudelka_auto_run)
{
    (void)psx_mod_register_activation_plugin(AR_PLUGIN_ID, ar_activate);
    for (int i = 0; i < KOUDELKA_REGIONS; ++i) {
        (void)psx_mod_register_instruction_plugin(AR_PLUGIN_ID, k_koudelka_regions[i].walk_pad_nor,
                                                  AR_NOR_WORD, ar_held_buttons);
        (void)psx_mod_register_instruction_plugin(AR_PLUGIN_ID, k_koudelka_regions[i].run_pad_nor,
                                                  AR_NOR_WORD, ar_held_buttons);
    }
}
