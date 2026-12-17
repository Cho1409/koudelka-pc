/* Koudelka PC - Wait on one button in battle (GitHub issue 19).
 *
 * The battle command menu (Action / Move / Wait / Status) ends a character's
 * turn with two presses down and a confirm. With this plugin, Square (the
 * menu does not use it) picks Wait right away, whatever the cursor is on.
 *
 * The menu is a widget of the BATTLE overlay. Its button handler, called once
 * per new press with the event's buttons at +0x18, is (USA addresses):
 *
 *   800D19F0 addiu sp, sp, -0x30         a0 = menu, a1 = pad event
 *   800D1A08 jal   0x8005618C            nonzero: the menus take no input now
 *   800D1A0C addu  a0, s0, zero
 *   800D1A10 bne   v0, zero, (return 1)
 *
 * It runs only while the command menu itself has the focus: the Action
 * submenu, target and move selection, Status and the field have their own
 * handlers. The four commands are child widgets of the menu, 0x78 bytes apart;
 * confirming one calls its "activate" method, which posts the command id
 * (4 Action, 5 Move, 6 Wait, 7 Status) back to the menu. On Square this
 * plugin makes the same checks and the same call on the Wait widget, so the
 * game runs its own Wait. Every other press goes to the original handler.
 *
 * On by default (launcher, Controls page). See docs/RE_NOTES.md, "Wait". */

#include "mod_plugins.h"
#include "cpu_state.h"
#include "koudelka_region.h"

#include <stdint.h>
#include <stdio.h>

#define BW_PLUGIN_ID "slus-01051.battle-wait"

enum {
    BW_MODULE_BATTLE = 5u,
    BW_PAD_BUTTONS = 0x18u, /* u16 in the pad event, active high */
    BW_SQUARE = 0x8000u,
    BW_ENTRY_WORD = 0x27BDFFD0u, /* addiu sp, sp, -0x30 */
    BW_LOCKED_CALL = 0x18u,      /* jal input_locked, from the handler's entry */
    BW_LIST = 0x3Cu,             /* menu: the scrolling list that holds the commands */
    BW_LIST_MOVING = 0x54u,      /* list: > 0 while it scrolls */
    BW_ITEM_DISABLED = 0x00u,
    BW_ITEM_VTABLE = 0x18u,      /* {this offset, function} pairs */
    BW_ITEM_ID = 0x68u,
    BW_VTABLE_ACTIVATE = 0x10u,
    BW_ID_WAIT = 6u
};

/* The PAL handler compares its "back" button with a mask in the game's button
 * map (map + 0x1EE, pointer loaded at +0x50) instead of a constant. If that
 * mask were Square, the button would not be free: leave it to the game. */
static int bw_square_free(const KoudelkaRegion *r)
{
    if (r->game_id[2] != 'E') return 1; /* SLUS, SLPS: constant buttons, none of them Square */
    const uint32_t hi = psx_mod_read_word(r->battle_menu_pad + 0x50u);
    const uint32_t lo = psx_mod_read_word(r->battle_menu_pad + 0x54u);
    if ((hi >> 16) != 0x3C02u || (lo >> 16) != 0x8C44u ||               /* lui v0 / lw a0, lo(v0) */
        psx_mod_read_word(r->battle_menu_pad + 0x5Cu) != 0x948201EEu)   /* lhu v0, 0x1EE(a0) */
        return 0;
    const uint32_t map = psx_mod_read_word((hi << 16) + (uint32_t)(int32_t)(int16_t)(lo & 0xFFFFu));
    return !(psx_mod_read_half(map + 0x1EEu) & BW_SQUARE);
}

static int s_logged;

static int bw_menu_pad(struct CPUState *cpu, uint32_t address)
{
    /* Other overlays and other releases have unrelated code at this address. */
    const KoudelkaRegion *r = koudelka_region();
    if (!r || (address & 0x1FFFFFFFu) != (r->battle_menu_pad & 0x1FFFFFFFu) ||
        psx_mod_read_word(r->overlay_base) != BW_MODULE_BATTLE)
        return 0;
    const uint32_t call = psx_mod_read_word(r->battle_menu_pad + BW_LOCKED_CALL);
    const int known = psx_mod_read_word(r->battle_menu_pad) == BW_ENTRY_WORD && (call >> 26) == 3u;
    if (!s_logged) {
        fprintf(stdout, "koudelka battle wait: %s %s release\n",
                known ? "Square picks Wait on the" : "unknown code, off on the", r->id);
        fflush(stdout);
        s_logged = 1;
    }
    const uint32_t menu = cpu->gpr[4], pad = cpu->gpr[5];
    if (!known || !(psx_mod_read_half(pad + BW_PAD_BUTTONS) & BW_SQUARE)) return 0;

    const uint32_t item = menu + r->battle_wait_item;
    if (psx_mod_read_word(item + BW_ITEM_ID) != BW_ID_WAIT || !bw_square_free(r)) return 0;

    /* The checks the game makes before it confirms a command. */
    const uint32_t ra = cpu->gpr[31];
    if (psx_mod_call_guest(cpu, 0x80000000u | ((call & 0x03FFFFFFu) << 2), ra, pad, 0, 0, 0) != 0) {
        cpu->gpr[2] = 1; /* the menus take no input now: the original returns 1 too */
        return 1;
    }
    const uint32_t list = psx_mod_read_word(menu + BW_LIST);
    if (!list || (int32_t)psx_mod_read_word(list + BW_LIST_MOVING) > 0 ||
        psx_mod_read_word(item + BW_ITEM_DISABLED) != 0)
        return 0;

    const uint32_t slot = psx_mod_read_word(item + BW_ITEM_VTABLE) + BW_VTABLE_ACTIVATE;
    const uint32_t self = item + (uint32_t)(int32_t)(int16_t)psx_mod_read_half(slot);
    (void)psx_mod_call_guest(cpu, psx_mod_read_word(slot + 4u), ra, self, 0, 0, 0);
    psx_mod_counter_add("battle_wait.used", 1);
    cpu->gpr[2] = 1; /* handled */
    return 1;
}

static void bw_activate(void) { s_logged = 0; }

PSX_MOD_CONSTRUCTOR(register_koudelka_battle_wait)
{
    (void)psx_mod_register_activation_plugin(BW_PLUGIN_ID, bw_activate);
    /* Every release's handler: only the built one is listed in game.toml
     * (mod_function_entry_funcs), and the callback checks the code. */
    for (int i = 0; i < KOUDELKA_REGIONS; ++i)
        if (k_koudelka_regions[i].battle_menu_pad)
            (void)psx_mod_register_function_filter_plugin(BW_PLUGIN_ID, k_koudelka_regions[i].battle_menu_pad,
                                                          bw_menu_pad);
}
