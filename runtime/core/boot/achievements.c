// FZFr's event list uses FAST Fusion's own race results, save records and Time Attack targets.
// The launcher owns the account, toasts and ranking. Keep just this player's progress here, so
// earning something outside the launcher still works when the player next connects.
#include "achievements.h"
#include "achievement_save.h"
#include "race_stats.h"
#include "cJSON.h"
#include "hacks.h"
#include "host.h"
#include "platform/platform.h"
#include "rl_achievements.h"

#include <stdio.h>
#include <stdlib.h>

typedef enum {
#define EVENT(name) ACH_##name,
#include "achievement_events.inc"
#undef EVENT
    COUNT
} Event;

static const char *const names[] = {
#define EVENT(name) #name,
#include "achievement_events.inc"
#undef EVENT
};

// Save order, including Zenshoh first in Carbium. No enum values or list positions go to disk.
#define TRACK(t) {ACH_win_##t, ACH_hero_##t, ACH_dev_##t}
static const struct { Event win, hero, dev; } tracks[] = {
    TRACK(guriin_paaku), TRACK(cuevas_del_sol), TRACK(redwood_forest),
    TRACK(vhale_valley), TRACK(yama_crest), TRACK(tempesta),
    TRACK(kuiper_outpost), TRACK(port_genkai), TRACK(nensho_crater),
    TRACK(mori_icepark), TRACK(chuoku_circuit), TRACK(vanilla_haze),
    TRACK(zenshoh_habitat), TRACK(alpine_trust), TRACK(sunahara_plains),
};
#undef TRACK
#define CUP(c) {ACH_cup_##c##_subsonic, ACH_cup_##c##_supersonic, ACH_cup_##c##_hypersonic}
static const Event cups[5][3] = {CUP(mercium), CUP(indigon), CUP(argium), CUP(iridigon), CUP(carbium)};
#undef CUP
static const Event sweep[3] = {ACH_all_cups_subsonic, ACH_all_cups_supersonic, ACH_all_cups_hypersonic};

enum { ALL = 0x7fff };
typedef struct {
    AchievementSave save;
    int wins, mirror, spins;
} Progress;

// Commits happen on a worker. Serialize them with presents and Photo Mode, including all use of cJSON.
static PlatMutex lock = PLAT_MUTEX_INIT;
static Progress progress;
static char path[2200], initial[1200];
static cJSON *unlocked;
static int active, dirty, casual, readonly;
static unsigned char earned[COUNT];

static void award(Event event, int earlier) {
    if (earned[event]) return;
    struct tm now;
    char stamp[32];
    if (!plat_gmtime((int64_t)(plat_unix_time_ns() / 1000000000), &now) ||
        !strftime(stamp, sizeof stamp, "%Y-%m-%dT%H:%M:%SZ", &now)) return;
    if (!cJSON_AddStringToObject(unlocked, names[event], stamp)) return;
    earned[event] = dirty = 1;
    if (earlier) rl_ach_event_earlier(names[event]);
    else {
        rt_log("achievement: %s", names[event]);
        rl_ach_event(names[event]);
    }
}

static int number(const cJSON *obj, const char *field, int max) {
    const cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, field);
    return cJSON_IsNumber(v) && v->valueint >= 0 && v->valueint <= max ? v->valueint : 0;
}

static void restore(void) {
    if (!plat_file_exists(path)) return;
    uint64_t size;
    uint8_t *data = plat_file_size(path) <= (1 << 20) ? plat_file_read(path, &size) : NULL;
    cJSON *root = data ? cJSON_ParseWithLengthOpts((char *)data, size + 1, NULL, 1) : NULL;
    free(data);
    const cJSON *facts = cJSON_GetObjectItemCaseSensitive(root, "facts");
    if (number(root, "version", 1) != 1 || !cJSON_IsObject(facts) ||
        !cJSON_IsObject(cJSON_GetObjectItemCaseSensitive(root, "unlocked"))) {
        rt_log("achievements: unrecognized %s, leaving it untouched", path);
        readonly = 1;
        cJSON_Delete(root);
        return;
    }
    cJSON_Delete(unlocked);
    unlocked = cJSON_DetachItemFromObjectCaseSensitive(root, "unlocked");
    AchievementSave *s = &progress.save;
    progress.wins = number(facts, "wins", ALL);
    progress.mirror = number(facts, "mirror", ALL);
    progress.spins = number(facts, "spins", 10);
    s->raced = number(facts, "raced", ALL);
    s->hero_wins = number(facts, "heroes", ALL);
    s->vehicles = number(facts, "vehicles", ALL);
    s->coins = number(facts, "max_credits", INT32_MAX);
    s->songs = number(facts, "songs", TRACK_SONG_COUNT);
    for (int i = 0; i < 3; ++i) {
        char key[16];
        snprintf(key, sizeof key, "cups_%d", i);
        s->cups[i] = number(facts, key, 31);
        snprintf(key, sizeof key, "dev_%d", i);
        s->dev_beaten[i] = number(facts, key, ALL);
    }
    const cJSON *pair;
    cJSON_ArrayForEach(pair, cJSON_GetObjectItemCaseSensitive(facts, "fusions")) {
        int p = pair->valueint;
        if (cJSON_IsNumber(pair) && p >= 0 && p < 225 && p % 15 != p / 15)
            s->fusions[p / 64] |= UINT64_C(1) << (p % 64);
    }
    cJSON_Delete(root);
    // Only known events count towards Legend. Preserve any newer IDs and timestamps in the file.
    for (int i = 0; i < COUNT; ++i) {
        earned[i] = cJSON_IsString(cJSON_GetObjectItemCaseSensitive(unlocked, names[i]));
        if (earned[i] && i != ACH_fusion_legend) rl_ach_event_earlier(names[i]);
    }
    if (earned[ACH_fusion_legend]) rl_ach_event_earlier(names[ACH_fusion_legend]);
}

static void persist(void) {
    if (!dirty || readonly) return;
    const AchievementSave *s = &progress.save;
    cJSON *root = cJSON_CreateObject();
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON *facts = cJSON_AddObjectToObject(root, "facts");
    cJSON_AddNumberToObject(facts, "wins", progress.wins);
    cJSON_AddNumberToObject(facts, "mirror", progress.mirror);
    cJSON_AddNumberToObject(facts, "spins", progress.spins);
    cJSON_AddNumberToObject(facts, "raced", s->raced);
    cJSON_AddNumberToObject(facts, "heroes", s->hero_wins);
    cJSON_AddNumberToObject(facts, "vehicles", s->vehicles);
    cJSON_AddNumberToObject(facts, "max_credits", s->coins);
    cJSON_AddNumberToObject(facts, "songs", s->songs);
    for (int i = 0; i < 3; ++i) {
        char key[16];
        snprintf(key, sizeof key, "cups_%d", i);
        cJSON_AddNumberToObject(facts, key, s->cups[i]);
        snprintf(key, sizeof key, "dev_%d", i);
        cJSON_AddNumberToObject(facts, key, s->dev_beaten[i]);
    }
    cJSON *pairs = cJSON_AddArrayToObject(facts, "fusions");
    for (int p = 0; p < 225; ++p)
        if (s->fusions[p / 64] & (UINT64_C(1) << (p % 64))) cJSON_AddItemToArray(pairs, cJSON_CreateNumber(p));
    cJSON_AddItemReferenceToObject(root, "unlocked", unlocked);
    char *text = cJSON_Print(root);
    cJSON_Delete(root);
    if (text && plat_file_write_atomic(path, text, strlen(text))) dirty = 0;
    else rt_log("achievements: cannot save %s", path);
    free(text);
}

#define EARN(event, condition) do { if (condition) award(ACH_##event, earlier); } while (0)

static void evaluate(int earlier) {
    const AchievementSave *s = &progress.save;
    int dev = 0, won = 0, dev_cup = 0, pairs = 0;
    for (int i = 0; i < 3; ++i) {
        dev |= s->dev_beaten[i];
        won |= s->cups[i];
        for (int cup = 0; cup < 5; ++cup) {
            if (s->cups[i] & (1 << cup)) award(cups[cup][i], earlier);
            if (((s->dev_beaten[i] >> (cup * 3)) & 7) == 7) dev_cup = 1;
        }
        if (s->cups[i] == 31) award(sweep[i], earlier);
    }
    for (int i = 0; i < 15; ++i) {
        if (progress.wins & (1 << i)) award(tracks[i].win, earlier);
        if (s->hero_wins & (1 << i)) award(tracks[i].hero, earlier);
        if (dev & (1 << i)) award(tracks[i].dev, earlier);
    }
    EARN(first_race, s->championship || won || progress.wins);
    EARN(first_win, progress.wins);
    EARN(first_podium, progress.wins || s->hero_wins);
    EARN(first_cup, won);
    EARN(mercium_champion, won & 1);
    EARN(carbium_cup, won & 16);
    EARN(tourist, s->raced == ALL);
    EARN(mirror_master, (progress.mirror | s->hero_wins) == ALL);
    EARN(hero_first, s->hero_wins);
    EARN(hero_five, __builtin_popcount(s->hero_wins) >= 5);
    EARN(hero_all, s->hero_wins == ALL);
    EARN(dev_time_first, dev);
    EARN(dev_time_cup, dev_cup);
    EARN(dev_time_all_subsonic, s->dev_beaten[0] == ALL);
    EARN(dev_time_all, (s->dev_beaten[0] & s->dev_beaten[1] & s->dev_beaten[2]) == ALL);
    EARN(first_purchase, __builtin_popcount(s->vehicles) > 3);
    EARN(garage_complete, s->vehicles == ALL);
    for (int i = 0; i < 4; ++i) pairs += __builtin_popcountll(s->fusions[i]);
    EARN(first_fusion, pairs);
    EARN(fusion_ten, pairs >= 10);
    EARN(fusion_fifty, pairs >= 50);
    EARN(fusion_a_plus, s->fusion_a_plus);
    EARN(credits_10k, s->coins >= 10000);
    EARN(credits_100k, s->coins >= 100000);
    EARN(jukebox_complete, s->songs == TRACK_SONG_COUNT);
    EARN(spin_out_ten, progress.spins >= 10);
    int complete = 1;
    for (int i = 0; i < COUNT; ++i)
        if (i != ACH_fusion_legend && !earned[i]) complete = 0;
    EARN(fusion_legend, complete);
    persist();
}

static void read_save(const char *directory, int earlier) {
    char file[1300];
    snprintf(file, sizeof file, "%s/save.bin", directory);
    int64_t n = plat_file_size(file);
    if (n <= 0 || n > (4 << 20)) return;
    uint64_t size;
    uint8_t *data = plat_file_read(file, &size);
    AchievementSave in;
    int ok = data && achievement_save(data, size, &in);
    free(data);
    if (!ok) return;
    AchievementSave *s = &progress.save;
    AchievementSave old = *s;
    for (int i = 0; i < 3; ++i) {
        s->cups[i] |= in.cups[i];
        s->dev_beaten[i] |= in.dev_beaten[i];
    }
    s->hero_wins |= in.hero_wins;
    s->raced |= in.raced;
    s->vehicles |= in.vehicles;
    for (int i = 0; i < 4; ++i) s->fusions[i] |= in.fusions[i];
    if (in.coins > s->coins) s->coins = in.coins;
    if (in.songs > s->songs) s->songs = in.songs;
    s->championship |= in.championship;
    s->fusion_a_plus |= in.fusion_a_plus;
    if (memcmp(&old, s, sizeof old)) dirty = 1;
    evaluate(earlier);
}

void achievements_save(const char *directory, int loaded) {
    plat_mutex_lock(&lock);
    if (!active) snprintf(initial, sizeof initial, "%s", directory);
    else {
        if (loaded) rl_ach_save_loaded();
        read_save(directory, loaded);
    }
    plat_mutex_unlock(&lock);
}

void achievements_start(void) {
    plat_mutex_lock(&lock);
    snprintf(path, sizeof path, "%s/achievements.json", rt_config()->profile);
    rl_ach_set_info("fzfr", rt_port_version);
    int connected = rl_ach_init("", NULL, NULL);
    rt_log("achievements: %s (%s)", connected ? "connected to RecompLauncher" : "local progress", path);
    unlocked = cJSON_CreateObject();
    active = 1;
#ifdef FZFR_DEBUG
    rl_ach_casual("debug");
    casual = 1;
#endif
    rl_ach_save_loaded();
    restore();
    if (*initial) read_save(initial, 1);
    plat_mutex_unlock(&lock);
}

void achievements_present(int coins) {
    plat_mutex_lock(&lock);
    if (active) {
        if (!casual && turbo_speed() > 1) {
            rl_ach_casual("turbo");
            casual = 1;
        }
        rl_ach_frame();
        // Track the high water mark between saves without writing the profile on every pickup.
        if (coins > progress.save.coins) {
            int old = progress.save.coins;
            progress.save.coins = coins;
            dirty = 1;
            if ((old < 10000 && coins >= 10000) || (old < 100000 && coins >= 100000)) evaluate(0);
        }
    }
    plat_mutex_unlock(&lock);
}

void achievements_race(const RaceResult *r) {
    if ((unsigned)r->track >= 15 || (unsigned)r->league >= 3) return;
    plat_mutex_lock(&lock);
    if (active) {
        int earlier = 0, bit = 1 << r->track, win = r->rank == 1;
        AchievementSave *s = &progress.save;
        s->raced |= bit;
        if (r->championship) {
            s->championship = 1;
            if (win) progress.wins |= bit;
            if (r->cup_finished) {
                if (r->cup_win) s->cups[r->league] |= 1 << (r->track / 3);
                EARN(perfect_cup, r->perfect_cup);
                EARN(perfect_hypersonic_cup, r->perfect_cup && r->league == 2);
                EARN(no_crash_cup, r->clean_cup);
                EARN(win_with_fusion, r->cup_win && r->fused_win);
            }
        }
        if (win && r->hero) {
            s->hero_wins |= bit;
            EARN(hero_no_boost_finish, r->low_energy);
            EARN(hero_untouched, r->untouched);
        }
        if (win && r->mirrored) progress.mirror |= bit;
        if (r->spins > 0 && progress.spins < 10) {
            progress.spins += r->spins;
            if (progress.spins > 10) progress.spins = 10;
        }
        EARN(first_podium, r->rank >= 1 && r->rank <= 3);
        EARN(comeback, win && r->comeback);
        EARN(photo_finish, win && r->photo_finish);
        EARN(phase_perfect_lap, r->phase_perfect);
        EARN(hyperjump_shortcut, r->hyperjump);
        EARN(split_screen, r->split);
        dirty = 1;
        evaluate(0);
    }
    plat_mutex_unlock(&lock);
}

void achievements_photo(void) {
    plat_mutex_lock(&lock);
    if (active && !earned[ACH_photo_mode]) {
        award(ACH_photo_mode, 0);
        evaluate(0);
    }
    plat_mutex_unlock(&lock);
}

void achievements_stop(void) {
    plat_mutex_lock(&lock);
    if (active) {
        persist();
        rl_ach_shutdown();
        cJSON_Delete(unlocked);
        active = 0;
    }
    plat_mutex_unlock(&lock);
}
