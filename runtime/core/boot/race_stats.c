// FAST Fusion 1.4. All offsets below are in the script structures and bytecode, not the guest executable.
// Read the same results as the scripts, without patching the race, relying on HUD text or writing to a save.
#include "race_stats.h"
#include "achievement_save.h"
#include "host.h"

#include <string.h>

enum { CHAMPIONSHIP = 1, HERO = 3, MULTI = 4, TIME_ATTACK = 7, STARTED = 3, FINISHED = 4 };
enum { MAX_PADS = 128 };

static float number(uint64_t at) {
    float value;
    memcpy(&value, (const void *)(uintptr_t)at, 4);
    return value;
}

static struct {
    uint64_t player, vehicle;
    int tick, lap, reported, ahead, jump_rank;
    int pad_count, touched, mismatch;
    uint64_t pads[MAX_PADS];
    RaceResult result;
} race;

static int next_track = -1, cup_league, perfect, clean;

// sVehicle::touchVehicle pays 3 coins for a boost hit, 5 for landing on a rival. collectCoins spaces
// them out with gYield(0.1). Count the first wait for the first coin of each award to the local ship.
// The 10-coin jump bonus uses this same routine. Ordinary pickups use gCollectCoinPlayer directly.
void race_stats_yield(const Cpu *c, const uint8_t *main_vm) {
    if (!main_vm || !race.vehicle || race.reported || c->x[8] != (uintptr_t)main_vm + 0xc9c5d) return;
    uint64_t vars = LD64(c->x[24]), top = LD64(c->x[25]), frame = vars + 4 * (top - LD32(c->x[23]));
    if (LD32(frame - 4)) return;   // gYield's elapsed time
    uint64_t ret = LD64(frame + 8);
    // Only the call at vehicle.vm 0x7d1df returns to pop 1, ++v10, load this->count.
    static const uint8_t after[] = {0x14,1,0, 0x40,10,0,9,0,10,0, 0x2b,0xfc,0xff,0,0,20,0};
    if (!mem_guest_heap_readable(ret, sizeof after) || memcmp((const void *)(uintptr_t)ret, after, sizeof after)) return;
    uint64_t caller = vars + 4 * (top - LD32(frame + 4));
    if (LD32(caller - 40)) return;   // coin index
    uint64_t lambda = LD64(caller + 16);
    if (!mem_guest_heap_readable(lambda, 24) || LD64(lambda + 12) != race.vehicle) return;
    int reward = (int)LD32(lambda + 20);
    if (reward == 3 || reward == 5) race.result.spins++;
}

// All sLoc.field entries covering one energy pad share its centre. Count the distinct non-jump
// pads once at the start, so a driver who misses one entirely can't earn a perfect lap.
static int count_pads(uint64_t level) {
    if (!mem_guest_heap_readable(level, 136800) || LD32(level + 160) != 495 * 228) return 0;
    unsigned n = LD32(level + 136796);   // sLevel.levelStats.locNumArray
    if (n > 495) return 0;
    uint64_t centres[MAX_PADS];
    int count = 0;
    for (unsigned i = 0; i < n; ++i) {
        uint64_t fields = level + 164 + i * 228 + 80;
        if (LD32(fields) != 2 * 44) return 0;
        for (int j = 0; j < 2; ++j) {
            uint64_t field = fields + 4 + j * 44;
            if (!LD32(field) || LD32(field + 36)) continue;
            int k = 0;
            while (k < count && memcmp((const void *)(uintptr_t)centres[k], (const void *)(uintptr_t)(field + 8), 12)) ++k;
            if (k == count) {
                if (count == MAX_PADS) return 0;
                centres[count++] = field + 8;
            }
        }
    }
    return count;
}

static void observe(uint64_t stats, int rank, int lap, float energy) {
    RaceResult *r = &race.result;
    if (rank > 0 && rank < 10) race.ahead = 1;
    if (rank == 10 && race.ahead) r->comeback = 1;
    if (LD32(stats + 396) == 2) {   // eJump::inAirJumpPlayer, excluding automatic jumps and falls
        if (rank > 0 && rank < race.jump_rank) r->hyperjump = 1;
        if (rank > race.jump_rank) race.jump_rank = rank;
    } else race.jump_rank = 0;
    if (!(energy >= 0.5f)) r->untouched = 0;
    if (lap != race.lap) {
        if (lap == race.lap + 1 && race.pad_count && !race.mismatch && race.touched == race.pad_count)
            r->phase_perfect = 1;
        race.touched = race.mismatch = 0;
        race.lap = lap;
    }
    // sVehicle::processTouchPhase records the pad even if the driver's phase was wrong.
    uint64_t pad = LD64(race.vehicle + 976);
    if (!pad || !race.pad_count || race.mismatch) return;
    unsigned ground = LD32(stats + 348);
    if ((ground && ground != LD32(stats + 344)) || LD32(stats + 360) == 2) race.mismatch = 1;
    if (LD32(stats + 360) != 1) return;
    for (int i = 0; i < race.touched; ++i)
        if (race.pads[i] == pad) return;
    if (race.touched < MAX_PADS) race.pads[race.touched++] = pad;
}

static void championship(uint64_t data, int count, int slot) {
    RaceResult *r = &race.result;
    if (slot == 0) {
        next_track = r->track;
        cup_league = r->league;
        clean = perfect = 1;
    }
    if (r->track != next_track || r->league != cup_league || slot != r->track % 3) {
        next_track = -1;
        return;
    }
    perfect &= r->rank == 1;
    clean &= LD32(race.player + 448 + 96) == 0;   // sSeriesResult.crashes
    if (slot < 2) {
        ++next_track;
        return;
    }
    next_track = -1;
    r->cup_finished = 1;
    r->perfect_cup = perfect;
    r->clean_cup = clean;

    // sLogic::updatePointsForFinishedRace has assigned pointsLastRace. The ranking screen adds
    // them to points later. In a tie let the game's saved bestRank determine the winner.
    unsigned total = LD32(race.player + 28) + LD32(race.player + 36);
    for (int i = 0; i < count; ++i) {
        uint64_t p = LD64(data + 8 * i);
        if (p != race.player && LD32(p + 28) + LD32(p + 36) >= total) return;
    }
    r->cup_win = 1;
    uint64_t machine = LD64(race.player + 48);
    r->fused_win = mem_guest_heap_readable(machine, 120) && LD32(machine + 116) < 15;
}

void race_stats_present(const uint8_t *main_vm) {
    // The linker replaces the global lookup in gGetMsgMap by a load of gGameStats's address.
    if (main_vm[0xc7ca9] != 0x25 || LD16(main_vm + 0xc7caa) != 1) return;
    uint64_t game = LD64(main_vm + 0xc7cac), info = game + 32;
    if (!mem_guest_heap_readable(game, 304)) return;
    int status = (int)LD32(game + 16), mode = (int)LD32(info + 212), tick = (int)LD32(game + 268);
    if (status != STARTED && status != FINISHED) {
        race.vehicle = 0;
        return;
    }
    if (mode != CHAMPIONSHIP && mode != HERO && mode != MULTI && mode != TIME_ATTACK) return;
    if (LD32(info + 156) || LD32(info + 164) >= 3) return;   // attract mode, unknown league
    if (race.vehicle && race.reported && tick >= race.tick) return;
    uint64_t players = LD64(info + 8);
    if (!mem_guest_heap_readable(players, 24)) return;
    uint64_t data = LD64(players + 8), bytes = LD64(players + 16);
    if (!bytes || bytes > 12 * 8 || bytes % 8 || !mem_guest_heap_readable(data, bytes)) return;
    int count = (int)(bytes / 8), humans = 0, laps = (int)LD32(info + 176);
    if (laps < 1 || laps > 5) return;
    uint64_t player = 0;
    float second = 0;
    for (int i = 0; i < count; ++i) {
        uint64_t p = LD64(data + 8 * i), s = p + 548;
        if (!mem_guest_heap_readable(p, 1252)) return;
        int finished = (int)LD32(s + 624) == laps && !LD32(s + 80) && number(s + 84) > 0;
        if (!LD32(p + 8) && (int)LD32(p + 24) >= 0) {   // sGameInfo::GetNumLocalPlayers
            if (!player) player = p;
            humans += finished;
        }
        if (finished && LD32(s + 72) == 2) second = number(s + 84);
    }
    if (!player) return;
    uint64_t stats = player + 548, vehicle = LD64(stats + 8);
    if (!mem_guest_heap_readable(vehicle, 992)) return;
    int lap = (int)LD32(stats + 624), rank = (int)LD32(stats + 72);
    if (mode == TIME_ATTACK) rank = 0;
    RaceResult *r = &race.result;
    if (vehicle != race.vehicle || tick < race.tick || lap < race.lap) {
        if (status != STARTED || lap != 0) return;
        uint64_t track = LD64(info + 132);
        if (!mem_guest_heap_readable(track, 616)) return;
        uint64_t filename = LD64(track + 608);
        if (!mem_guest_heap_readable(filename, 3) || LD8(filename + 2)) return;
        int id = achievement_track((const char *)(uintptr_t)filename);
        if (id < 0) return;
        race = (typeof(race)){.player = player, .vehicle = vehicle, .pad_count = count_pads(LD64(vehicle + 296))};
        r->track = id;
        r->league = (int)LD32(info + 164);
        r->championship = mode == CHAMPIONSHIP;
        r->hero = r->untouched = mode == HERO;
        r->mirrored = r->hero || LD32(info + 172);
        if (!r->championship) next_track = -1;
    }
    race.tick = tick;
    float energy = number(stats + 352);
    observe(stats, rank, lap, energy);
    // raceEnd fills in estimated times for unfinished opponents. Always require our own final lap.
    if (lap != laps || !humans || LD32(stats + 80) || !(number(stats + 84) > 0)) return;
    if (mode != TIME_ATTACK && (rank < 1 || rank > count)) return;
    if ((r->championship || mode == MULTI) && status != FINISHED) return;
    race.reported = 1;
    r->rank = rank;
    r->split = mode == MULTI && humans >= 2;
    r->low_energy = r->hero && energy >= 0 && energy < 0.05f;
    float margin = second - number(stats + 84);
    r->photo_finish = rank == 1 && margin > 0 && margin < 0.1f;
    r->comeback &= rank == 1;
    if (r->championship) championship(data, count, (int)LD32(info + 160));
    achievements_race(r);
}
