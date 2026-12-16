/* Koudelka PC - per-release game addresses.
 *
 * Every Koudelka release (USA, Europe, France, Germany, Italy, Spain, Japan)
 * has its own boot EXE, so the code and the static data move. One build
 * compiles one release (tools/region.py stages it), but the plugins keep the
 * table of all of them and find the running one by looking at the guest code:
 * each release has the two cheat stores at its own addresses.
 *
 * Addresses come from matching the USA code against each EXE by instruction
 * pattern (docs/RE_NOTES.md, "Outras versões"). Heap addresses (party, story
 * flags) cannot be matched that way: a release whose heap addresses were not
 * checked in a running game has ram_checked = 0, and the plugins that need
 * them stay off there. */
#ifndef KOUDELKA_REGION_H
#define KOUDELKA_REGION_H

#include "mod_plugins.h"

#include <stdint.h>

typedef struct KoudelkaRegion {
    const char *id;       /* "usa", "europe", ... (tools/region.py) */
    const char *game_id;  /* serial of disc 1 */
    /* Code */
    uint32_t item_store;  /* sb v1, 0x8C(a0): item/ammo count use */
    uint32_t timer_store; /* sw v0, 0x1C4(a1) (Japan: 0x174): game timer update */
    uint32_t timer_store_word;
    uint32_t pose_clock;  /* func_80041C18 in the USA EXE (character animation clock) */
    uint32_t walk_pad_nor; /* nor v0, zero, v0 on the held buttons: player walking */
    uint32_t run_pad_nor;  /* the same in the handler for the player running */
    uint32_t overlay_base; /* MOVIE/FIELD/BATTLE/CAPTURE/GAMEEND; word 0 = module id */
    uint32_t effect_base;  /* EFFECT.BIN, right after BATTLE.BIN */
    uint32_t unit_tag;     /* pointer that starts every battle unit; 0 = not found yet */
    /* Static data */
    uint32_t vblank_counter; /* frames since the game started; also the EXE text end */
    uint32_t cd_seek_loc;    /* CdlLOC of the last CD seek */
    /* Heap (valid only with ram_checked) */
    int ram_checked;
    uint32_t story_flags, story_flags_end;
    uint32_t level[3], exp[3]; /* James, Edward, Koudelka */
    uint32_t heap_end;         /* enemy units live below the party structs */
} KoudelkaRegion;

#define KR_ITEM_STORE_WORD 0xA083008Cu

/* USA heap layout, used by releases that share it (ram_checked tells). */
#define KR_USA_HEAP 0x801D93F0u, 0x801D9460u, {0x801CE03Fu, 0x801CFA37u, 0x801D142Fu}, \
                    {0x801CE114u, 0x801CFB0Cu, 0x801D1504u}, 0x801CD000u

static const KoudelkaRegion k_koudelka_regions[] = {
    {"usa", "SLUS-01051", 0x8008AFB4u, 0x800621CCu, 0xACA201C4u, 0x80041C18u, 0x80072654u, 0x800727FCu,
     0x800B6DF0u, 0x800D5DACu, 0x80017ADCu, 0x800A4540u, 0x800B2E18u, 1, KR_USA_HEAP},
    /* Heaps checked in a running game (first battle won, 2026-12-15). Japan's
     * party struct is 12 bytes shorter between +0x50 and +0x78 (level +0x6F,
     * EXP +0x144); its story flags start 4 bytes earlier, like France,
     * Germany and Spain. */
    {"europe", "SLES-02897", 0x8008B390u, 0x800624FCu, 0xACA201C4u, 0x80041D24u, 0x80072A04u, 0x80072BD4u,
     0x800B71D0u, 0x800D6218u, 0x80017AF0u, 0x800A491Cu, 0x800B31F4u, 1, 0x801D93F0u, 0x801D9460u,
     {0x801CE02Bu, 0x801CFA2Bu, 0x801D142Bu}, {0x801CE100u, 0x801CFB00u, 0x801D1500u}, 0x801CD000u},
    {"france", "SLES-02898", 0x8008B310u, 0x80062504u, 0xACA201C4u, 0x80041DBCu, 0x8007298Cu, 0x80072B54u,
     0x800B7140u, 0x800D6220u, 0x80017B88u, 0x800A489Cu, 0x800B3174u, 1, 0x801D93ECu, 0x801D945Cu,
     {0x801CE027u, 0x801CFA27u, 0x801D1427u}, {0x801CE0FCu, 0x801CFAFCu, 0x801D14FCu}, 0x801CD000u},
    {"germany", "SLES-02899", 0x8008B3F0u, 0x80062564u, 0xACA201C4u, 0x80041D6Cu, 0x80072A6Cu, 0x80072C34u,
     0x800B7228u, 0x800D62ECu, 0x80017B38u, 0x800A497Cu, 0x800B3254u, 1, 0x801D93ECu, 0x801D945Cu,
     {0x801CE027u, 0x801CFA27u, 0x801D1427u}, {0x801CE0FCu, 0x801CFAFCu, 0x801D14FCu}, 0x801CD000u},
    {"italy", "SLES-02900", 0x8008B3D8u, 0x800625CCu, 0xACA201C4u, 0x80041D78u, 0x80072A54u, 0x80072C1Cu,
     0x800B7208u, 0x800D62CCu, 0x80017B44u, 0x800A4964u, 0x800B323Cu, 1, 0x801D93F0u, 0x801D9460u,
     {0x801CE02Bu, 0x801CFA2Bu, 0x801D142Bu}, {0x801CE100u, 0x801CFB00u, 0x801D1500u}, 0x801CD000u},
    {"spain", "SLES-02901", 0x8008B42Cu, 0x80062620u, 0xACA201C4u, 0x80041DC8u, 0x80072AA8u, 0x80072C70u,
     0x800B7278u, 0x800D6358u, 0x80017B94u, 0x800A49B8u, 0x800B3290u, 1, 0x801D93ECu, 0x801D945Cu,
     {0x801CE027u, 0x801CFA27u, 0x801D1427u}, {0x801CE0FCu, 0x801CFAFCu, 0x801D14FCu}, 0x801CD000u},
    {"japan", "SLPS-02460", 0x80089ACCu, 0x80060E28u, 0xACA20174u, 0x800418DCu, 0x80070FD4u, 0x8007117Cu,
     0x800B59F0u, 0x800D4B24u, 0x800179B8u, 0x800A3004u, 0x800B1A10u, 1, 0x801D93ECu, 0x801D945Cu,
     {0x801CE097u, 0x801CFA87u, 0x801D1477u}, {0x801CE16Cu, 0x801CFB5Cu, 0x801D154Cu}, 0x801CD000u},
};
#define KOUDELKA_REGIONS ((int)(sizeof k_koudelka_regions / sizeof k_koudelka_regions[0]))

/* The release whose EXE is in RAM, or NULL before the game has loaded it.
 * Cheap enough to call every VBlank: after the first hit it is cached. */
static inline const KoudelkaRegion *koudelka_region(void)
{
    static const KoudelkaRegion *found;
    if (found) return found;
    for (int i = 0; i < KOUDELKA_REGIONS; ++i) {
        const KoudelkaRegion *r = &k_koudelka_regions[i];
        if (psx_mod_read_word(r->item_store) == KR_ITEM_STORE_WORD &&
            psx_mod_read_word(r->timer_store) == r->timer_store_word)
            return found = r;
    }
    return 0;
}

#endif
