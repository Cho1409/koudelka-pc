/* Koudelka PC - Recomp Achievements.
 *
 * Reports achievement events to RecompLauncher through the RecompAchievements
 * library (third_party/RecompAchievements). Outside RecompLauncher every call
 * does nothing, so the plugin is always built in. The achievement list itself
 * (titles, points, icons) lives on recomplauncher.com and maps the event names
 * below; docs/achievements/koudelka.json is the draft we submit.
 *
 * The library also gets a reader for PS1 memory (console "psx"), so a list can
 * use memory rules too and the launcher's dev tools can show RAM.
 *
 * Every achievement here is a predicate on game RAM, checked once per VBlank:
 *   - true after it was seen false since the last load: earned now (event)
 *   - true from the first look after a load: the save already had it
 *     (event_earlier, kept but never Ranked)
 * A memory card load shows as a jump of the play timer. Save states and
 * rewind restore guest RAM behind the game's back: they make the session
 * Casual, and so does any cheat that is turned on.
 *
 * Plain events too: "movie_<NAME>" when a movie plays, and "win_d<disc>_hp_<N>"
 * or "lose_d<disc>_hp_<N>" when a battle ends (N = max HP of the strongest
 * enemy), which is how the list recognizes bosses. The endings are movies:
 * SC19 after beating Elaine, SC20 after losing to her.
 *
 * Test without the launcher: set RL_ACH_TEST to the list file
 * (docs/achievements/koudelka.json); unlocks are written to the console and to
 * rl_achievements_test.log. See docs/RE_NOTES.md, section Achievements.
 *
 * RetroAchievements (casual) runs next to it through the same library and the
 * same memory reader: the player signs in once in the launcher (Saves page),
 * which leaves retroachievements.json (user name and token, never the
 * password) next to the executable. Only the USA release has a set there; the
 * game is identified by the RetroAchievements fingerprint of the disc in the
 * drive (the EXE is checked by the recompiler, so the copy is known). Cheats
 * pause it; a save state or rewind load resets half-done rules. */

#include "mod_plugins.h"

#include <rl_achievements.h>
#include <rl_retroachievements.h>

#include "host_osd.h"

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

#define KA_PLUGIN_ID "slus-01051.achievements"

#ifndef KOUDELKA_VERSION
#define KOUDELKA_VERSION "0.0.0"
#endif

/* cheats.c: number of cheats turned on in cheats.txt. */
int koudelka_cheats_on(void);

/* ---- Game RAM (per release: koudelka_region.h, docs/RE_NOTES.md) ------ */

/* The running release; achievements wait until it is known, and stay off on a
 * release whose heap addresses were not checked (ram_checked). */
static const KoudelkaRegion *s_r;

/* Word 0 of the overlay at the release's overlay base is its module id. */
#define KA_MODULE_ADDR (s_r->overlay_base)
enum { KA_MOD_FIELD = 4, KA_MOD_BATTLE = 5, KA_MOD_MOVIE = 6, KA_MOD_CAPTURE = 7,
       KA_MOD_GAMEEND = 8 };

/* Play time in frames since the game started (the "Reset Timer" cheat's word);
 * a save load restores it. */
#define KA_PLAY_TIMER (s_r->vblank_counter)

/* CdlLOC (BCD minute, second, sector) of the game's last CD seek. A movie
 * streams from one seek, so during playback it names the movie file. */
#define KA_CD_SEEK_LOC (s_r->cd_seek_loc)

/* Movie files (MOVIE/ on each disc). Playing one fires "movie_<name>"; the
 * achievement list maps scenes to achievements, so a fix needs no rebuild. */
static const char *const k_movies[] = {
    "SC01", "SC01_0", "SC02", "SC02_0", "SC03", "SC03_0", "SC04", "SC04_0", "SC05",
    "SC05_0", "SC06", "SC06_0", "SC07", "SC07_0", "SC08", "SC08_0", "SC09", "SC09_0",
    "SC10", "SC10_0", "SC11", "SC11_0", "SC12", "SC12_0", "SC13", "SC13_0", "SC14",
    "SC14_0", "SC15", "SC15_0", "SC16", "SC16_0", "SC17", "SC17_0", "SC18", "SC18_0",
    "SC19", "SC19_0", "SC20", "SC20_0", "SC21_0", "ENDING",
};
#define KA_MOVIES ((int)(sizeof k_movies / sizeof k_movies[0]))

/* Story flags (bits the field scripts set; the USA first battle sets
 * 0x801D9400 bit 5). */
#define KA_STORY_FLAGS (s_r->story_flags)
#define KA_STORY_FLAGS_END (s_r->story_flags_end)

/* Party: James, Edward, Koudelka. Level byte and experience word. */
#define k_level (s_r->level)
#define k_exp (s_r->exp)
#define KA_KOUDELKA 2

/* Battle units (party and enemies) start with this pointer; current and max HP
 * are halfwords at +0x14/+0x16. Enemy units live on the heap below the party
 * structs. */
#define KA_UNIT_TAG (s_r->unit_tag)
#define KA_HEAP_BEGIN 0x80100000u
#define KA_HEAP_END (s_r->heap_end)

/* ---- State ------------------------------------------------------------ */

typedef struct KaGoal {
    const char *event;
    int (*test)(void);
    int live_only;  /* can only happen live (a new game) */
    int seen_false; /* seen false since the last load */
    int reported;   /* already sent this session */
} KaGoal;

static int s_module;         /* stable module id, 0 while unknown */
static uint32_t s_module_raw;
static int s_module_frames;
static uint32_t s_timer;
static int s_timer_valid;
static uint32_t s_battle_exp; /* party experience when the battle began */
static int s_in_battle;
static uint32_t s_battles_won;  /* total over all sessions (stats file) */
static int s_stats_loaded;
static int s_started;
static int s_movie_disc = -1;          /* disc the extents below belong to */
static uint32_t s_movie_lba[KA_MOVIES]; /* first sector, 0 = not on this disc */
static uint32_t s_movie_sectors[KA_MOVIES];
static uint32_t s_movie_sent[(KA_MOVIES + 31) / 32];
static uint32_t s_seek_lba;
static uint32_t s_enemy_max_hp; /* strongest enemy seen in this battle */
static int s_enemies_alive;     /* enemies with HP left at the last look */
static int s_battle_frames;
static int s_seek_frames;

/* ---- Helpers ---------------------------------------------------------- */

static uint32_t ka_read_ram(uint32_t address, uint8_t *buffer, uint32_t n, void *ud)
{
    (void)ud;
    /* rcheevos PS1 map: 0x000000-0x1FFFFF main RAM, 0x200000-0x2003FF scratchpad. */
    uint32_t base;
    if (address < 0x200000u && n <= 0x200000u - address) base = 0x80000000u;
    else if (address >= 0x200000u && address < 0x200400u && n <= 0x200400u - address)
        base = 0x1F800000u - 0x200000u;
    else return 0;
    for (uint32_t i = 0; i < n; ++i) buffer[i] = psx_mod_read_byte(base + address + i);
    return n;
}

static int ka_max_level(void)
{
    int best = 0;
    for (int i = 0; i < 3; ++i) {
        const int lv = psx_mod_read_byte(k_level[i]);
        if (lv <= 99 && lv > best) best = lv;
    }
    return best;
}

static uint32_t ka_party_exp(void)
{
    uint32_t sum = 0;
    for (int i = 0; i < 3; ++i) sum += psx_mod_read_word(k_exp[i]);
    return sum;
}

static int ka_in_game(void)
{
    return s_module == KA_MOD_FIELD || s_module == KA_MOD_BATTLE;
}

static int ka_path_next_to_exe(const char *name, char *out, size_t cap)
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
    return snprintf(out, cap, "%s%s", exe, name) < (int)cap;
}

/* Battles won are counted by us (the game keeps no count), in
 * achievements_stats.txt next to the executable. */
static void ka_stats_load(void)
{
    char path[4200];
    s_stats_loaded = 1;
    if (!ka_path_next_to_exe("achievements_stats.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "rb");
    if (!f) return;
    char line[128];
    while (fgets(line, sizeof line, f)) {
        unsigned long v;
        if (sscanf(line, "battles_won=%lu", &v) == 1) s_battles_won = (uint32_t)v;
    }
    fclose(f);
}

static void ka_stats_save(void)
{
    char path[4200];
    if (!ka_path_next_to_exe("achievements_stats.txt", path, sizeof path)) return;
    FILE *f = fopen(path, "wb");
    if (!f) return;
    fprintf(f, "battles_won=%lu\n", (unsigned long)s_battles_won);
    fclose(f);
}

/* ---- Goals ------------------------------------------------------------ */

/* A new game starts with the story flags clear; every save has some set. */
static int t_new_game(void)
{
    if (s_module != KA_MOD_FIELD) return 0;
    for (uint32_t a = KA_STORY_FLAGS; a < KA_STORY_FLAGS_END; a += 4)
        if (psx_mod_read_word(a)) return 0;
    return 1;
}
/* Only in the game: during the boot the EXP word can still hold leftover bytes
 * (seen on the Europe release). */
static int t_first_battle(void) { return ka_in_game() && psx_mod_read_word(k_exp[KA_KOUDELKA]) > 0; }
static int t_level_20(void) { return ka_in_game() && ka_max_level() >= 20; }
static int t_level_40(void) { return ka_in_game() && ka_max_level() >= 40; }
static int t_disc(int n) { return ka_in_game() && psx_mod_mounted_disc() >= n; }
static int t_disc_2(void) { return t_disc(2); }
static int t_disc_3(void) { return t_disc(3); }
static int t_disc_4(void) { return t_disc(4); }
static int t_battles_100(void) { return s_battles_won >= 100u; }
static int t_battles_300(void) { return s_battles_won >= 300u; }

static KaGoal s_goals[] = {
    {"new_game", t_new_game, 1, 0, 0},
    {"first_battle_won", t_first_battle, 0, 0, 0},
    {"reach_disc_2", t_disc_2, 0, 0, 0},
    {"reach_disc_3", t_disc_3, 0, 0, 0},
    {"reach_disc_4", t_disc_4, 0, 0, 0},
    {"level_20", t_level_20, 0, 0, 0},
    {"level_40", t_level_40, 0, 0, 0},
    {"battles_won_100", t_battles_100, 0, 0, 0},
    {"battles_won_300", t_battles_300, 0, 0, 0},
};
#define KA_GOALS ((int)(sizeof s_goals / sizeof s_goals[0]))

static void ka_forget_seen(void)
{
    for (int i = 0; i < KA_GOALS; ++i) s_goals[i].seen_false = 0;
}

static void ka_check_goals(void)
{
    for (int i = 0; i < KA_GOALS; ++i) {
        KaGoal *g = &s_goals[i];
        if (g->reported) continue;
        if (!g->test()) {
            /* Only a look inside the game counts: the title screen says nothing. */
            if (ka_in_game()) g->seen_false = 1;
            continue;
        }
        if (g->seen_false || g->live_only) rl_ach_event(g->event);
        else rl_ach_event_earlier(g->event);
        g->reported = 1;
        psx_mod_counter_add("achievements.events", 1);
    }
}

/* ---- Movies ----------------------------------------------------------- */

static void ka_movie_extents(void)
{
    const int disc = psx_mod_mounted_disc();
    if (disc == s_movie_disc) return;
    s_movie_disc = disc;
    for (int i = 0; i < KA_MOVIES; ++i) {
        char path[48];
        uint32_t lba = 0, size = 0;
        const char *ext = strchr(k_movies[i], '_') || !strcmp(k_movies[i], "ENDING") ? "MCF" : "STR";
        snprintf(path, sizeof path, "MOVIE/%s.%s", k_movies[i], ext);
        if (!psx_mod_disc_file_extent(path, &lba, &size)) lba = size = 0;
        s_movie_lba[i] = lba;
        s_movie_sectors[i] = (size + 2047u) / 2048u;
    }
}

static int ka_bcd(uint8_t v) { return (v >> 4) * 10 + (v & 15); }

static void ka_check_movie(void)
{
    ka_movie_extents();
    const uint8_t m = psx_mod_read_byte(KA_CD_SEEK_LOC);
    const uint8_t sec = psx_mod_read_byte(KA_CD_SEEK_LOC + 1);
    const uint8_t f = psx_mod_read_byte(KA_CD_SEEK_LOC + 2);
    const int abs_sector = ka_bcd(m) * 4500 + ka_bcd(sec) * 75 + ka_bcd(f);
    const uint32_t lba = abs_sector >= 150 ? (uint32_t)(abs_sector - 150) : 0;
    if (lba != s_seek_lba) {
        s_seek_lba = lba;
        s_seek_frames = 0;
        return;
    }
    /* A movie holds one seek for its whole length; a field read moves on. */
    if (++s_seek_frames != 60 || s_module != KA_MOD_MOVIE) return;
    for (int i = 0; i < KA_MOVIES; ++i) {
        if (!s_movie_lba[i] || lba < s_movie_lba[i] || lba >= s_movie_lba[i] + s_movie_sectors[i])
            continue;
        if (s_movie_sent[i / 32] & (1u << (i % 32))) return;
        s_movie_sent[i / 32] |= 1u << (i % 32);
        char event[32];
        snprintf(event, sizeof event, "movie_%s", k_movies[i]);
        rl_ach_event(event);
        psx_mod_counter_add("achievements.movies", 1);
        return;
    }
}

/* ---- Battles ---------------------------------------------------------- */

/* Strongest enemy (by max HP) on the heap, and how many still have HP. */
/* Each unit counts with the max HP it had when first seen in the battle: an
 * enemy can raise its own stats during the fight (the first one goes from 256
 * to 289), which would change the event the list maps. */
#define KA_MAX_UNITS 32
static uint32_t s_unit_addr[KA_MAX_UNITS];
static int s_units;

static void ka_scan_enemies(void)
{
    int alive = 0;
    for (uint32_t a = KA_HEAP_BEGIN; a < KA_HEAP_END; a += 4) {
        if (psx_mod_read_word(a) != KA_UNIT_TAG) continue;
        const uint32_t hp = psx_mod_read_half(a + 0x14), max = psx_mod_read_half(a + 0x16);
        if (max == 0 || hp > max) continue;
        if (hp > 0) ++alive;
        int seen = 0;
        for (int i = 0; i < s_units && !seen; ++i) seen = s_unit_addr[i] == a;
        if (seen || s_units >= KA_MAX_UNITS) continue;
        s_unit_addr[s_units++] = a;
        if (max > s_enemy_max_hp) s_enemy_max_hp = max;
    }
    s_enemies_alive = alive;
}

/* Bosses have no flag of their own: a battle ends with "win_d<disc>_hp_<max HP>"
 * or "lose_d<disc>_hp_<max HP>", for the strongest enemy in it, and the list
 * maps the bosses' values (docs/achievements/koudelka.json). */
static void ka_battle_over(int won)
{
    if (s_enemy_max_hp == 0) return;
    char event[48];
    snprintf(event, sizeof event, "%s_d%d_hp_%lu", won ? "win" : "lose", psx_mod_mounted_disc(),
             (unsigned long)s_enemy_max_hp);
    rl_ach_event(event);
}

/* ---- Per-frame -------------------------------------------------------- */

static void ka_update_module(void)
{
    const uint32_t raw = psx_mod_read_word(KA_MODULE_ADDR);
    if (raw != s_module_raw) {
        s_module_raw = raw;
        s_module_frames = 0;
        return;
    }
    /* An overlay being read in can show a half-written header: wait a little. */
    if (++s_module_frames < 4) return;
    const int id = (raw >= KA_MOD_FIELD && raw <= 9u) ? (int)raw : 0;
    if (id == s_module) return;
    const int was = s_module;
    s_module = id;
    if (id == KA_MOD_BATTLE) {
        s_in_battle = 1;
        s_battle_exp = ka_party_exp();
        s_enemy_max_hp = 0;
        s_enemies_alive = 0;
        s_units = 0;
        s_battle_frames = 0;
    } else if (was == KA_MOD_BATTLE && s_in_battle) {
        s_in_battle = 0;
        /* Won: the party got experience, or no enemy had HP left at the last
         * look (boss battles give no experience). A lost battle ends in
         * GAMEEND, or in the story when it is the last one. */
        const int won = id != KA_MOD_GAMEEND &&
                        (ka_party_exp() > s_battle_exp || (s_enemy_max_hp > 0 && s_enemies_alive == 0));
        if (won) {
            ++s_battles_won;
            ka_stats_save();
            psx_mod_counter_add("achievements.battles_won", 1);
        }
        ka_battle_over(won);
    }
}

static void ka_update_timer(void)
{
    const uint32_t t = psx_mod_read_word(KA_PLAY_TIMER);
    if (s_timer_valid && (t < s_timer || t - s_timer > 600u)) {
        /* A memory card load (or a new game) replaced the play time. */
        if (t > 600u) {
            rl_ach_save_loaded();
            psx_mod_counter_add("achievements.save_loads", 1);
        }
        ka_forget_seen();
    }
    s_timer = t;
    s_timer_valid = 1;
}

/* ---- RetroAchievements (casual) --------------------------------------- */

/* Fingerprints RetroAchievements lists for Koudelka (game 11369), one per
 * disc of the USA release (Redump). Other releases have no set there. */
static const char *const k_ra_usa_hashes[4] = {
    "5b5b52b6b96e0a0332d5847ef01dcb93", /* Disc 1, SLUS-01051 */
    "0519941953534ff6b4fabe0839046dbd", /* Disc 2, SLUS-01100 */
    "f2c124961ad4a86863f49d519d3752c1", /* Disc 3, SLUS-01101 */
    "2fb9963960b3671050ab3dedd992a805", /* Disc 4, SLUS-01102 */
};

static int s_ra_tried;     /* looked at the release and the sign-in once */
static int s_ra_on;        /* rl_ra_enable worked */
static int s_ra_loaded;    /* the game's fingerprint was given */
static int s_ra_held = -1; /* last rl_ra_hold value */

static void ka_ra_notice(const rl_ra_notice_t *n, void *ud)
{
    (void)ud;
    char line[320];
    int ms = 3000;
    switch (n->kind) {
    case RL_RA_NOTICE_UNLOCK:
        snprintf(line, sizeof line, "RetroAchievements: %s (%u) - %s", n->title, (unsigned)n->points, n->text);
        ms = 5000;
        break;
    case RL_RA_NOTICE_COMPLETED:
        snprintf(line, sizeof line, "RetroAchievements: %s", n->title);
        ms = 6000;
        break;
    case RL_RA_NOTICE_GAME_READY:
    case RL_RA_NOTICE_SIGN_IN_AGAIN:
    case RL_RA_NOTICE_SERVER_ERROR:
    case RL_RA_NOTICE_DISCONNECTED:
    case RL_RA_NOTICE_RECONNECTED:
        snprintf(line, sizeof line, "RetroAchievements: %s", n->text);
        break;
    case RL_RA_NOTICE_PROGRESS:
        snprintf(line, sizeof line, "RetroAchievements: %s %s", n->title, n->text);
        ms = 2000;
        break;
    default: /* signed in, not found, challenges: log only */
        line[0] = 0;
        break;
    }
    fprintf(stdout, "koudelka retroachievements: [%d] %s | %s\n", n->kind, n->title, n->text);
    fflush(stdout);
    if (line[0]) host_osd_push(line, ms);
}

/* Folder of the executable in UTF-8 (the library opens its files as UTF-8),
 * with the trailing separator. */
static int ka_exe_dir_utf8(char *out, size_t cap)
{
#if defined(_WIN32)
    wchar_t exe[MAX_PATH];
    DWORD n = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return 0;
    wchar_t *slash = wcsrchr(exe, L'\\');
    if (!slash) return 0;
    slash[1] = 0;
    return WideCharToMultiByte(CP_UTF8, 0, exe, -1, out, (int)cap, NULL, NULL) > 0;
#else
    return ka_path_next_to_exe("", out, cap);
#endif
}

static void ka_ra_start(const KoudelkaRegion *r)
{
    if (strcmp(r->id, "usa") != 0 || !rl_ra_available()) return;
    char dir[4096];
    if (!ka_exe_dir_utf8(dir, sizeof dir)) return;
    /* retroachievements.json there: the launcher's sign-in. Without it the
     * library stays signed out and sends nothing. */
    rl_ra_set_data_dir(dir);
    rl_ra_on_notice(ka_ra_notice, NULL);
    s_ra_on = rl_ra_enable("KoudelkaPC", KOUDELKA_VERSION);
    fprintf(stdout, "koudelka retroachievements: %s\n", s_ra_on ? rl_ra_user_agent() : "not enabled");
    fflush(stdout);
}

static void ka_ra_vblank(void)
{
    if (!s_ra_tried) {
        const KoudelkaRegion *r = koudelka_region();
        if (!r) return;
        s_ra_tried = 1;
        ka_ra_start(r);
    }
    if (!s_ra_on) return;
    if (!s_ra_loaded) {
        const int disc = psx_mod_mounted_disc();
        rl_ra_load_game_hash(k_ra_usa_hashes[disc >= 1 && disc <= 4 ? disc - 1 : 0]);
        s_ra_loaded = 1;
    }
    const int hold = koudelka_cheats_on() > 0;
    if (hold != s_ra_held) {
        rl_ra_hold(hold);
        s_ra_held = hold;
    }
}

static void ka_vblank(void)
{
    if (!psx_mod_game_started()) return;
    ka_ra_vblank();
    if (!s_r) {
        const KoudelkaRegion *r = koudelka_region();
        if (!r) return;
        if (!r->ram_checked || !r->unit_tag) {
            static int logged;
            if (!logged) {
                fprintf(stdout, "koudelka achievements: off on the %s release (RAM addresses not checked yet)\n",
                        r->id);
                fflush(stdout);
                logged = 1;
            }
            return;
        }
        s_r = r;
    }
    if (!s_started) {
        s_started = 1;
        if (!s_stats_loaded) ka_stats_load();
        /* cheats.txt was read when the plan activated. */
        if (koudelka_cheats_on() > 0) rl_ach_casual("cheats");
    }
    ka_update_module();
    /* Enemies are set up after the battle overlay starts: look twice a second. */
    if (s_module == KA_MOD_BATTLE && s_in_battle && (s_battle_frames++ % 30) == 15) ka_scan_enemies();
    ka_update_timer();
    ka_check_goals();
    ka_check_movie();
    rl_ach_frame();
}

static void ka_savestate_loaded(void)
{
    rl_ach_casual("save_state");
    if (s_ra_on) rl_ra_reset();
    /* Guest RAM changed behind the game: what is true now was not earned live. */
    ka_forget_seen();
    s_timer_valid = 0;
    s_in_battle = 0;
    s_module = 0;
    s_module_raw = 0;
}

static void ka_activate(void)
{
    rl_ach_set_info("koudelka-pc", NULL);
    const int connected = rl_ach_init("psx", ka_read_ram, NULL);
    s_module = 0;
    s_module_raw = 0;
    s_timer_valid = 0;
    s_in_battle = 0;
    s_started = 0;
    s_movie_disc = -1;
    memset(s_movie_sent, 0, sizeof s_movie_sent);
    for (int i = 0; i < KA_GOALS; ++i) s_goals[i].seen_false = s_goals[i].reported = 0;
    fprintf(stdout, "koudelka achievements: %s\n",
            connected ? "connected to RecompLauncher" : "not started by RecompLauncher");
    fflush(stdout);
    /* A new session restarts the game: half-done RetroAchievements rules too. */
    if (s_ra_on) rl_ra_reset();
}

PSX_MOD_CONSTRUCTOR(register_koudelka_achievements)
{
    (void)psx_mod_register_activation_plugin(KA_PLUGIN_ID, ka_activate);
    (void)psx_mod_register_vblank_plugin(KA_PLUGIN_ID, ka_vblank);
    (void)psx_mod_register_savestate_plugin(KA_PLUGIN_ID, ka_savestate_loaded);
}
