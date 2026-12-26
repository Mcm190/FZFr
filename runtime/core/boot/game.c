// Game time advances in fixed updates, 60 a second or 120 (game_rate). A present can cover several updates.
#include <stdatomic.h>
#include <stdint.h>

#include "hacks.h"
#include "host.h"

static _Atomic uint64_t ticks;       // game time since the first present, in 60 Hz ticks
static _Atomic uint64_t first_ns;    // when the first present was
static _Atomic int last_interval = 1;
static _Atomic unsigned updates;
static _Atomic int to_draw;          // of the next updates, how many draw whatever the catch-up says

void frame_step_draw_next(int n) {
    if (atomic_load_explicit(&to_draw, memory_order_relaxed) < n) atomic_store_explicit(&to_draw, n, memory_order_relaxed);
}

// The engine calls this once per update, before it decides whether to build a picture. Mode 0 draws every
// update and mode 4 every other one. Keep those minimums, carrying fractions of a tick between pictures.
// Sample only at the start of each group so the cost of a skipped update counts exactly once.
uint32_t frame_step_draw(uint32_t mode, uint32_t flags) {
    static uint64_t last;
    static int64_t credit;
    static int remaining, previous;
    const int64_t tick = 1000000000;   // elapsed nanoseconds times the rate, so a tick is exact
    const int rate = game_rate(), most = 4 * rate / 60;   // updates a picture may cover
    static int previous_rate;
    int base = mode == 4 ? 2 : 1;
    if ((mode != 0 && mode != 4) || turbo_speed() != 1) {
        last = 0;
        return flags;
    }
    if (previous != base || previous_rate != rate) last = 0;
    if (!last) remaining = 0;
    if (!remaining) {
        uint64_t now = kern_now_ns(), dt = now - last;
        // Don't replay a pause or load. Bound catch-up work even if the CPU itself can't keep up.
        // Round to the nearest update, e.g. 66,666,666 ns is just short of four whole ticks.
        if (!last || dt > 150000000) credit = tick / 2;
        else credit += (int64_t)dt * rate - base * tick;
        if (credit < -2 * tick) credit = -2 * tick;
        if (credit > most * tick) credit = most * tick;
        remaining = base;
        while (credit >= tick && remaining < most) {
            remaining++;
            credit -= tick;
        }
        last = now;
        previous = base;
        previous_rate = rate;
    }
    int due = atomic_load_explicit(&to_draw, memory_order_relaxed);
    if (due > 0) {   // a picture of its own: the updates it would have covered too are still owed
        atomic_store_explicit(&to_draw, due - 1, memory_order_relaxed);
        credit += (remaining - 1) * tick;
        remaining = 1;
    }
    atomic_fetch_add_explicit(&updates, 1, memory_order_relaxed);
    return --remaining ? flags & ~2u : flags | 2u;
}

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
    // Keep the requested interval for frame generation. Input scripts follow the updates actually run.
    // The original game code, turbo and builds without the patch use the requested interval as before.
    unsigned count = atomic_exchange_explicit(&updates, 0, memory_order_relaxed);
    if (!count) count = (unsigned)interval;
    static unsigned part;   // of a tick, in updates
    unsigned per_tick = (unsigned)game_rate() / 60;
    part += count;
    atomic_fetch_add_explicit(&ticks, part / per_tick, memory_order_relaxed);
    part %= per_tick;
#ifdef FZFR_DEBUG
    // Count guest presents only. Generated frames never enter this function.
    static uint64_t start, frames, steps;
    uint64_t now = kern_now_ns();
    if (start) {
        frames++;
        steps += count;
        if (now - start < 2000000000ull) return;
        double seconds = (now - start) * 1e-9;
        rt_log("debug: %.2f presents/s, %.2f game updates/s, interval %d, total ticks %llu",
               frames / seconds, steps / seconds, interval, (unsigned long long)frame_step_ticks());
    }
    start = now;
    frames = steps = 0;
#endif
}
