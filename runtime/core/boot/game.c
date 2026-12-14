// The game clock the runtime reads (host.h frame_step_*), counted from the game's presents: each one advances it by its
// present interval. What the player's settings change in the game itself is in game_video.c.
#include <stdatomic.h>
#include <stdint.h>

#include "host.h"

static _Atomic uint64_t ticks;       // game time since the first present, in 60 Hz ticks
static _Atomic uint64_t first_ns;    // when the first present was
static _Atomic int last_interval = 1;

int64_t frame_step_world_us(void) {
    uint64_t t0 = atomic_load_explicit(&first_ns, memory_order_acquire);
    return t0 ? (int64_t)((kern_now_ns() - t0) / 1000) : -1;
}

uint64_t frame_step_ticks(void) { return atomic_load_explicit(&ticks, memory_order_relaxed); }

int frame_present_interval(void) { return atomic_load_explicit(&last_interval, memory_order_relaxed); }

void frame_step_present(uint64_t display_ns, int interval) {
    (void)display_ns;
    uint64_t none = 0;
    atomic_compare_exchange_strong(&first_ns, &none, kern_now_ns());
    if (interval < 1) interval = 1;
    atomic_store_explicit(&last_interval, interval, memory_order_relaxed);
    atomic_fetch_add_explicit(&ticks, (uint64_t)interval, memory_order_relaxed);
#ifdef FZFR_DEBUG
    // Count guest presents only. Generated frames never enter this function.
    static uint64_t start, frames, steps;
    uint64_t now = kern_now_ns();
    if (start) {
        frames++;
        steps += interval;
        if (now - start < 2000000000ull) return;
        double seconds = (now - start) * 1e-9;
        rt_log("debug: %.2f presents/s, %.2f interval ticks/s, interval %d, total ticks %llu",
               frames / seconds, steps / seconds, interval, (unsigned long long)frame_step_ticks());
    }
    start = now;
    frames = steps = 0;
#endif
}
