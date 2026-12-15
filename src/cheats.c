/* Koudelka PC - cheat engine.
 *
 * Applies the PS1 GameShark / Action Replay codes the launcher's Cheats page
 * keeps in cheats.txt (next to the game executable). The file is read when the
 * mod plan activates, so a change takes effect at the next game start.
 *
 * cheats.txt format (written by the launcher):
 *   [x] Name        a cheat that is on ([ ] = off)
 *   AAAAAAAA VVVV   one code per line, applied every guest VBlank
 *
 * Supported code types (the GameShark constant-write subset):
 *   80aaaaaa vvvv   16-bit write
 *   30aaaaaa 00vv   8-bit write
 *   D0/D1/D2/D3     run the next code if the 16-bit value at aaaaaa is
 *                   equal / different / less / greater than vvvv
 *   E0/E1/E2/E3     the same with an 8-bit value
 * Other types are skipped and counted.
 *
 * Writes into executable code cannot work as RAM writes: the game runs
 * statically recompiled C, not the instruction words in RAM. The known code
 * cheats for this version are store-NOP patches (they turn a store into
 * "addiu zero, zero, imm"). Each has an equivalent here: the store's effective
 * address is redirected to a private sink, so the store happens but changes
 * nothing the game reads. Those stores are listed in game.toml
 * [recompiler] mod_instruction_sites. Any other write into code is skipped and
 * counted. Like a real cheat device, a patch stays on once applied. */

#include "mod_plugins.h"
#include "koudelka_region.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#endif

#define KC_PLUGIN_ID "slus-01051.cheats"
#define KC_MAX_CODES 2048

/* The launcher's codes are for the USA release (SLUS-01051): its main EXE loads
 * at 0x80010000 and its last function returns at 0x800A450C; data follows.
 * MOVIE/FIELD/BATTLE/CAPTURE/GAMEEND load at 0x800B6DF0 and EFFECT at
 * 0x800D5DAC. On another release (koudelka_region.h) only the two store
 * patches carry over, moved to that release's stores; RAM writes are skipped
 * there because its data addresses differ. */
#define KC_EXE_TEXT_BEGIN 0x80010000u
#define KC_EXE_TEXT_END 0x800A4540u
#define KC_OVERLAY_BEGIN 0x800B6DF0u
#define KC_OVERLAY_END 0x80100000u

/* Store-NOP patches with a native equivalent, as the USA codes name them. */
typedef struct KcStorePatch {
    uint32_t site;     /* the store instruction (USA) */
    uint32_t expected; /* its original word */
} KcStorePatch;

static const KcStorePatch k_store_patches[] = {
    {0x8008AFB4u, 0xA083008Cu}, /* sb v1, 0x8C(a0): item/ammo count use */
    {0x800621CCu, 0xACA201C4u}, /* sw v0, 0x1C4(a1): game timer update */
};
#define KC_STORE_PATCHES ((int)(sizeof k_store_patches / sizeof k_store_patches[0]))
static int s_store_patch_on[KC_STORE_PATCHES];
static uint32_t s_sink;
static int s_ram_skipped_logged;

/* The running release's store for patch k (0 item, 1 timer). */
static uint32_t kc_region_site(const KoudelkaRegion *r, int k)
{
    return k ? r->timer_store : r->item_store;
}

typedef struct KcCode {
    uint32_t address; /* full code word: type in the top byte */
    uint16_t value;
} KcCode;

static KcCode s_codes[KC_MAX_CODES];
static int s_code_count;
static int s_cheat_count;
static int s_skipped_types;

static int kc_is_code_address(uint32_t a)
{
    return (a >= KC_EXE_TEXT_BEGIN && a < KC_EXE_TEXT_END) ||
           (a >= KC_OVERLAY_BEGIN && a < KC_OVERLAY_END);
}

static uint32_t kc_guest(uint32_t code) { return 0x80000000u | (code & 0x001FFFFFu); }

/* Index of the store-NOP patch this code write is, or -1. */
static int kc_store_patch_for(uint32_t a, uint32_t value, int bytes)
{
    for (int k = 0; k < KC_STORE_PATCHES; ++k)
        if (bytes == 2 && a == k_store_patches[k].site + 2u && value == 0x2400u)
            return k;
    return -1;
}

static void kc_write(const KoudelkaRegion *r, uint32_t a, uint32_t value, int bytes)
{
    if (kc_is_code_address(a)) {
        const int k = kc_store_patch_for(a, value, bytes);
        if (k >= 0) s_store_patch_on[k] = 1;
        return;
    }
    if (r != &k_koudelka_regions[0]) {
        if (!s_ram_skipped_logged) {
            fprintf(stdout, "koudelka cheats: %s release: RAM codes are for the USA release, skipped\n",
                    r->id);
            fflush(stdout);
            s_ram_skipped_logged = 1;
        }
        psx_mod_counter_add("cheats.ram_write_skipped_region", 1);
        return;
    }
    if (bytes == 2) {
        if (psx_mod_read_half(a) != (uint16_t)value) psx_mod_write_half(a, (uint16_t)value);
    } else {
        if (psx_mod_read_byte(a) != (uint8_t)value) psx_mod_write_byte(a, (uint8_t)value);
    }
}

static int kc_condition(uint32_t type, uint32_t a, uint16_t want)
{
    const int wide = type < 0xE0u;
    const uint32_t have = wide ? psx_mod_read_half(a) : psx_mod_read_byte(a);
    const uint32_t ref = wide ? want : (want & 0xFFu);
    switch (type & 0x0Fu) {
    case 0: return have == ref;
    case 1: return have != ref;
    case 2: return have < ref;
    case 3: return have > ref;
    default: return 0;
    }
}

static void kc_vblank(void)
{
    if (!psx_mod_game_started()) return;
    const KoudelkaRegion *r = koudelka_region();
    if (!r) return;
    for (int i = 0; i < s_code_count; ++i) {
        const KcCode *c = &s_codes[i];
        const uint32_t type = c->address >> 24;
        const uint32_t a = kc_guest(c->address);
        switch (type) {
        case 0x80u: kc_write(r, a & ~1u, c->value, 2); break;
        case 0x30u: kc_write(r, a, c->value & 0xFFu, 1); break;
        case 0xD0u: case 0xD1u: case 0xD2u: case 0xD3u:
        case 0xE0u: case 0xE1u: case 0xE2u: case 0xE3u:
            if (!kc_condition(type, type < 0xE0u ? (a & ~1u) : a, c->value)) ++i;
            break;
        default: break; /* rejected at load */
        }
    }
}

static int kc_hex(const char *s, int n, uint32_t *out)
{
    uint32_t v = 0;
    for (int i = 0; i < n; ++i) {
        const char ch = s[i];
        uint32_t d;
        if (ch >= '0' && ch <= '9') d = (uint32_t)(ch - '0');
        else if (ch >= 'a' && ch <= 'f') d = (uint32_t)(ch - 'a' + 10);
        else if (ch >= 'A' && ch <= 'F') d = (uint32_t)(ch - 'A' + 10);
        else return 0;
        v = (v << 4) | d;
    }
    *out = v;
    return 1;
}

static int kc_supported(uint32_t type)
{
    return type == 0x80u || type == 0x30u || (type >= 0xD0u && type <= 0xD3u) ||
           (type >= 0xE0u && type <= 0xE3u);
}

static int kc_cheats_path(char *out, size_t cap)
{
#if defined(_WIN32)
    char exe[MAX_PATH];
    DWORD n = GetModuleFileNameA(NULL, exe, (DWORD)sizeof exe);
    if (n == 0 || n >= sizeof exe) return 0;
#else
    char exe[4096];
    ssize_t n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (n <= 0) return 0;
    exe[n] = 0;
#endif
    char *slash = strrchr(exe, '/');
#if defined(_WIN32)
    char *back = strrchr(exe, '\\');
    if (!slash || (back && back > slash)) slash = back;
#endif
    if (slash) slash[1] = 0;
    else exe[0] = 0;
    return snprintf(out, cap, "%scheats.txt", exe) < (int)cap;
}

static void kc_load(void)
{
    s_code_count = s_cheat_count = s_skipped_types = 0;
    for (int k = 0; k < KC_STORE_PATCHES; ++k) s_store_patch_on[k] = 0;
    char path[4200];
    if (!kc_cheats_path(path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char line[512];
    int on = 0, pending_cond = 0;
    while (fgets(line, sizeof line, f)) {
        char *s = line;
        while (*s == ' ' || *s == '\t') ++s;
        size_t len = strlen(s);
        while (len && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' ||
                       s[len - 1] == '\t'))
            s[--len] = 0;
        if (!len || s[0] == '#') continue;
        if (len >= 3 && s[0] == '[' && s[2] == ']') {
            on = (s[1] == 'x' || s[1] == 'X');
            if (on) ++s_cheat_count;
            /* A condition never runs past the end of its cheat. */
            if (pending_cond && s_code_count) --s_code_count;
            pending_cond = 0;
            continue;
        }
        if (!on) continue;
        uint32_t address, value;
        if (len < 13 || !kc_hex(s, 8, &address) || (s[8] != ' ' && s[8] != '\t')) continue;
        char *v = s + 9;
        while (*v == ' ' || *v == '\t') ++v;
        if (!kc_hex(v, 4, &value)) continue;
        const uint32_t type = address >> 24;
        if (!kc_supported(type)) {
            ++s_skipped_types;
            /* The code a condition guarded is gone: drop the condition too. */
            if (pending_cond && s_code_count) --s_code_count;
            pending_cond = 0;
            continue;
        }
        if ((type == 0x80u || type == 0x30u) && kc_is_code_address(kc_guest(address)) &&
            kc_store_patch_for(kc_guest(address) & (type == 0x80u ? ~1u : ~0u), value & 0xFFFFu,
                               type == 0x80u ? 2 : 1) < 0) {
            ++s_skipped_types;
            if (pending_cond && s_code_count) --s_code_count;
            pending_cond = 0;
            continue;
        }
        if (s_code_count >= KC_MAX_CODES) break;
        s_codes[s_code_count].address = address;
        s_codes[s_code_count].value = (uint16_t)value;
        ++s_code_count;
        pending_cond = (type >= 0xD0u);
    }
    if (pending_cond && s_code_count) --s_code_count;
    fclose(f);
}

/* Cheats turned on in cheats.txt at the last activation (achievements.c). */
int koudelka_cheats_on(void) { return s_cheat_count; }

static uint32_t kc_store_sink(const struct CPUState *cpu, uint32_t pc, uint32_t instruction,
                              uint32_t effective_address)
{
    (void)cpu; (void)instruction;
    const KoudelkaRegion *r = koudelka_region();
    if (!s_sink || !r) return effective_address;
    for (int k = 0; k < KC_STORE_PATCHES; ++k)
        if (s_store_patch_on[k] && (pc & 0x1FFFFFFFu) == (kc_region_site(r, k) & 0x1FFFFFFFu))
        {
            psx_mod_counter_add(k ? "cheats.timer_store_skipped" : "cheats.item_store_skipped", 1);
            return s_sink + (effective_address & 3u);
        }
    return effective_address;
}

static void kc_activate(void)
{
    kc_load();
    int wants_sink = 0;
    for (int i = 0; i < s_code_count; ++i) {
        const uint32_t type = s_codes[i].address >> 24;
        if ((type == 0x80u || type == 0x30u) && kc_is_code_address(kc_guest(s_codes[i].address)))
            wants_sink = 1;
    }
    if (wants_sink && !s_sink) s_sink = psx_mod_alloc_guest_memory(16u, 16u);
    fprintf(stdout, "koudelka cheats: %d on, %d codes, %d unsupported codes skipped%s\n",
            s_cheat_count, s_code_count, s_skipped_types,
            s_sink ? ", store patches ready" : "");
    fflush(stdout);
}

PSX_MOD_CONSTRUCTOR(register_koudelka_cheats)
{
    (void)psx_mod_register_activation_plugin(KC_PLUGIN_ID, kc_activate);
    (void)psx_mod_register_vblank_plugin(KC_PLUGIN_ID, kc_vblank);
    /* Every release's stores: the live-RAM word guard keeps each one to its
     * own release, and only the built release lists its sites in game.toml. */
    for (int i = 0; i < KOUDELKA_REGIONS; ++i) {
        const KoudelkaRegion *r = &k_koudelka_regions[i];
        (void)psx_mod_register_memory_address_plugin(KC_PLUGIN_ID, r->item_store,
                                                     KR_ITEM_STORE_WORD, kc_store_sink);
        (void)psx_mod_register_memory_address_plugin(KC_PLUGIN_ID, r->timer_store,
                                                     r->timer_store_word, kc_store_sink);
    }
}
