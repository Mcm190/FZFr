// Drive game.c with a synthetic clock. See tools/debug/README.md for the standalone build.
#undef NDEBUG
#include <assert.h>

#include "hacks.h"
#include "host.h"

static uint64_t now;
static int speed = 1, rate = 60;
uint64_t kern_now_ns(void) { return now; }
int turbo_speed(void) { return speed; }
int game_rate(void) { return rate; }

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

// Slow pictures of fps a second, and scripts that wait two frames for one (#17), starting in any update: the updates
// before the script goes on have to draw. The game keeps its speed but for what a wait's pictures owe past the catch-up's limit.
static void waits(uint32_t mode, int fps) {
    int wait = 2 * rate / 60, left = 0, drawn = 0, updates = 0, count = 0, begun = 0;
    now += 1000000000;
    while (!(frame_step_draw(mode, 5) & 2)) {}
    frame_step_present(now, 1);
    uint64_t start = now;
    for (int i = 1; i <= 20 * fps;) {
        if (!count) now = start + i * 1000000000ull / fps;
        int draw = !!(frame_step_draw(mode, 5) & 2);
        updates++, count++;
        assert(count <= 4 * rate / 60);
        if (left) {   // an update after the one it began in; the last is the one it goes on in
            if (--left) drawn += draw;
            else assert(drawn == wait - 1);
        } else if (updates % 97 == 0) {
            frame_step_draw_next(wait - 1);
            left = wait, drawn = 0, begun++;
        }
        if (draw) frame_step_present(now, 1), count = 0, i++;
    }
    int most = 4 * rate / 60, owed = (wait - 1) * (rate / fps + 1) - most;
    assert(updates <= 20 * rate + most && updates >= 20 * rate - most - begun * (owed > 0 ? owed + most : most));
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

    // 120 updates a second: the same game time at 120, 60, 43 and 24 pictures a second, in 60 Hz ticks
    rate = 120;
    static const int fps[] = {120, 60, 43, 24};
    for (int k = 0; k < 4; k++) {
        now += 1000000000;
        for (int n = 0; !n || !(frame_step_draw(0, 5) & 2);) n++;
        frame_step_present(now, 1);
        uint64_t start = now;
        ticks = frame_step_ticks();
        int updates = 0;
        for (int i = 1; i <= 10 * fps[k]; i++) {
            now = start + i * 1000000000ull / fps[k];
            int count = 1;
            while (!(frame_step_draw(0, 5) & 2)) count++;
            assert(count <= 8);
            if (fps[k] == 120) assert(count == 1);
            updates += count;
            frame_step_present(now, 1);
        }
        assert(updates == 1200);
        assert(frame_step_ticks() - ticks >= 599 && frame_step_ticks() - ticks <= 601);
    }
    for (rate = 60; rate <= 120; rate += 60)
        for (int fps = 20; fps <= 43; fps++) waits(0, fps);
    rate = 60;
    for (int fps = 20; fps <= 28; fps++) waits(4, fps);
    return 0;
}
