// Live FAST Fusion 1.4 results. Track and league follow save order, rank starts at one.
#pragma once

#include "cpu.h"

typedef struct {
    int track, league, rank, championship, hero, mirrored, split;
    int comeback, photo_finish, low_energy, untouched, phase_perfect, hyperjump, spins;
    int cup_finished, cup_win, perfect_cup, clean_cup, fused_win;
} RaceResult;

void race_stats_present(const uint8_t *main_vm);
void race_stats_yield(const Cpu *c, const uint8_t *main_vm);
void achievements_race(const RaceResult *result);
