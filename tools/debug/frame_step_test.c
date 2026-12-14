// Drive game.c with a synthetic clock. See tools/debug/README.md for the standalone build.
#undef NDEBUG
#include <assert.h>

#include "hacks.h"
#include "host.h"

static uint64_t now;
static int speed = 1;
uint64_t kern_now_ns(void) { return now; }
int turbo_speed(void) { return speed; }

static int picture(int interval) {
    uint64_t before = frame_step_ticks();
    int n = 0;
    for (;;) {
        n++;
        assert(n <= 4);
        uint32_t flags = frame_step_draw(interval == 2 ? 4 : 0, 5);
        assert((flags & ~2u) == 5);
        if (flags & 2) break;
    }
    frame_step_present(now, interval);
    assert(frame_step_ticks() == before + n && frame_present_interval() == interval);
    return n;
}

static void run(int interval, int fps) {
    now += 1000000000;
    assert(picture(interval) == interval);
    uint64_t start = now, ticks = frame_step_ticks();
    for (int i = 1; i <= 10 * fps; i++) {
        now = start + i * 1000000000ull / fps;
        int count = picture(interval);
        assert(count >= interval);
        if (fps == 24) assert(count == 2 || count == 3);
        if (fps * interval == 60) assert(count == interval);
    }
    assert(frame_step_ticks() - ticks == 600);
}

int main(void) {
    for (int interval = 1; interval <= 2; interval++) {
        run(interval, 60 / interval);
        run(interval, 25);
        run(interval, 24);
        run(interval, 15);
    }
    run(1, 43);
    // Switch between short and long frame times, then recover to 60 fps.
    uint64_t ticks = frame_step_ticks();
    for (int i = 0; i < 100; i++) {
        now += 20000000;
        picture(1);
        now += 55000000;
        picture(1);
    }
    assert(frame_step_ticks() - ticks == 450);
    now += 16666667;
    assert(picture(1) == 1);
    now += 100000000;
    assert(picture(1) == 4);
    now += 2000000000;
    assert(picture(1) == 1);
    assert(picture(2) == 2);
    speed = 3;
    assert(frame_step_draw(0, 5) == 5);
    speed = 1;
    assert(frame_step_draw(3, 7) == 7);
    ticks = frame_step_ticks();
    frame_step_present(now, 2);
    assert(frame_step_ticks() - ticks == 2);
    return 0;
}
