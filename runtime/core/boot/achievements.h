// Recomp Achievements. Called for one active player profile per process.
#pragma once

void achievements_start(void);   // the script and its Time Attack benchmarks are known
void achievements_save(const char *directory, int loaded);
void achievements_present(int coins);
void achievements_photo(void);
void achievements_stop(void);
