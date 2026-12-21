// Facts that can be recovered from the game's own save, including on an existing profile.
#pragma once
#include <stddef.h>
#include <stdint.h>

enum { TRACK_SONG_COUNT = 37 };   // mainMenu::menuJukebox, including Credits and both extra tracks

typedef struct {
    uint16_t cups[3], hero_wins, raced, dev_beaten[3], vehicles;
    uint64_t fusions[4];   // bit first * 15 + second, even after dismantling
    int coins, songs, championship, fusion_a_plus;
} AchievementSave;

int achievement_track(const char *filename);   // two-digit filename to save order, -1 if unknown
void achievement_benchmarks(const void *scripts, size_t len);
int achievement_save(const void *bytes, size_t len, AchievementSave *out);
