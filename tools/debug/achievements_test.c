// Exercise the real evaluator, on-disk profile and SDK transport without game files.
// Built and run in a disposable directory by achievements_test.py.
#include <assert.h>
#include <stdarg.h>
#include <sys/stat.h>
#include "achievements.c"

const char rt_port_version[] = "1.0.17";
const RtConfig *rt_config(void) { static const RtConfig c = {.profile = "."}; return &c; }
void rt_log(const char *fmt, ...) { (void)fmt; }
int turbo_speed(void) { return 1; }
void plat_mutex_lock(PlatMutex *m) { (void)m; }
void plat_mutex_unlock(PlatMutex *m) { (void)m; }
uint64_t plat_unix_time_ns(void) { return 1700000000000000000ull; }
int plat_gmtime(int64_t t, struct tm *out) { return gmtime_r(&t, out) != NULL; }
int64_t plat_file_size(const char *file) { struct stat st; return stat(file, &st) ? -1 : st.st_size; }
int plat_file_exists(const char *file) { return plat_file_size(file) >= 0; }
uint8_t *plat_file_read(const char *file, uint64_t *size) {
    FILE *f = fopen(file, "rb");
    assert(f);
    *size = plat_file_size(file);
    uint8_t *data = calloc(1, *size + 1);
    assert(data && fread(data, 1, *size, f) == *size);
    fclose(f);
    return data;
}
int plat_file_write_atomic(const char *file, const void *buf, size_t n) {
    FILE *f = fopen(file, "wb");
    assert(f && fwrite(buf, 1, n, f) == n);
    return !fclose(f);
}

int main(int argc, char **argv) {
    achievements_save(".", 1);
    achievements_start();
    achievements_present(0);
    if (argc == 1) {
        for (int i = 0; i < COUNT; ++i) assert(!earned[i]);
        RaceResult r = {.championship=1, .rank=1};
        for (int i = 0; i < 3; ++i) {
            r.track = i;
            r.cup_finished = r.cup_win = r.perfect_cup = r.clean_cup = i == 2;
            achievements_race(&r);
        }
        assert(earned[ACH_first_win] && earned[ACH_first_podium] && earned[ACH_first_race]);
        assert(earned[ACH_mercium_champion] && earned[ACH_cup_mercium_subsonic]);
        assert(earned[ACH_no_crash_cup] && earned[ACH_perfect_cup] && !earned[ACH_all_cups_subsonic]);
        assert(!earned[ACH_perfect_hypersonic_cup]);
        progress.save.dev_beaten[0] = ALL;
        evaluate(0);
        assert(earned[ACH_dev_time_all_subsonic] && earned[ACH_dev_time_cup] && !earned[ACH_dev_time_all]);
        achievements_present(10000);
        achievements_present(0);
        assert(earned[ACH_credits_10k] && !earned[ACH_credits_100k]);
    } else if (!strcmp(argv[1], "finish")) {
        assert(progress.save.coins == 10000 && progress.save.dev_beaten[0] == ALL);
        assert(progress.wins == 7 && !earned[ACH_fusion_legend]);
        achievements_save("live", 0);
        assert(earned[ACH_garage_complete] && earned[ACH_fusion_fifty] && earned[ACH_jukebox_complete]);
        assert(earned[ACH_all_cups_hypersonic] && earned[ACH_hero_all]);
        progress.save.dev_beaten[1] = ALL;
        progress.save.dev_beaten[2] = ALL - 1;
        evaluate(0);
        assert(!earned[ACH_dev_time_all]);
        progress.save.dev_beaten[2] = ALL;
        for (int i = 0; i < 15; ++i) {
            RaceResult r = {.championship=1, .track=i, .league=2, .rank=1, .spins=1, .cup_finished=i%3 == 2,
                            .cup_win=1, .perfect_cup=1, .fused_win=1, .comeback=1, .photo_finish=1,
                            .phase_perfect=1, .hyperjump=1};
            achievements_race(&r);
        }
        RaceResult hero = {.hero=1, .rank=1, .low_energy=1};
        achievements_race(&hero);
        hero.low_energy = 0;
        hero.untouched = 1;
        achievements_race(&hero);
        RaceResult split = {.rank=2, .split=1};
        achievements_race(&split);
        assert(!earned[ACH_fusion_legend]);
        for (int i = 0; i < COUNT; ++i)
            if (i != ACH_fusion_legend && i != ACH_photo_mode) assert(earned[i]);
        achievements_photo();
        achievements_photo();
        assert(earned[ACH_fusion_legend]);
    }
    achievements_stop();
    return 0;
}
