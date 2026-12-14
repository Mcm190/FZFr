// Fast Fusion's video settings as the PC's: output resolution, render resolution, graphics quality and frame rate, live.
//
// The game's own choice of them is in its scripts. sIngameCam's frame (scripts.vma, main.vm) reads the saved Graphics
// mode (performance, balanced, quality, ultra_quality) and, when it changed, sets for that mode the display size, the
// size of the upscaled picture, what its 3D picture is divided by on each axis, the frame rate and whether every second
// frame is skipped (ultra_quality in a race: 30 pictures a second of a game that still steps 60 times). Those are
// constants in the script's code, so the settings are written over them in the loaded script, and the game follows as it
// follows its own menu: it makes its frame buffers and upscaler again. Nothing in the game's files changes.
//
// Its Options page's Graphics row becomes the way into the runtime's menu: A opens it there, and the panel beside the row
// lists the settings in use.
//
// The scripts are changed as the game loads them, before they run, and after that only those constants. Every constant is
// checked against the known script first; a script that differs is left alone. The script sets the present interval with a
// marker for a number (ONCE, TWICE, OPEN_MENU), so nvnWindowSetPresentInterval hears of every set-up, with the
// interpreter's registers: x20 the thread, x23, x24 and x25 where its running function's variables are.
#include "cfg.h"
#include "cpu.h"
#include "gfx.h"
#include "host.h"
#include "menu.h"
#include "game_video.h"

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Offsets in scripts.vma (FAST Fusion 1.4)
#define SCRIPTS_SIZE 2812656u
#define ONCE 78        // the markers: interval 1
#define TWICE 79       // interval 2
#define OPEN_MENU 77   // the Graphics row: "open the menu"
#define PANEL 76       // the Graphics row's panel is about to be made
#define PUSH_TWICE 0xd1528u   // push 2, push 1: the intervals the set-up asks for
#define PUSH_ONCE 0xd155cu
#define CALL_TWICE 0xd1530u   // the calls with them, and the two of the Graphics row: the interpreter's place then
#define CALL_ONCE 0xd1564u
#define CALL_MENU (ROW_PRESS + 6)
#define CALL_PANEL (PANEL_CODE + 6)
#define SAVED_VAR 41   // the set-up's variable with the address of the saved data's address
#define DEVICE_WINDOW 0x6640   // the engine's device: where its window is in it, and the interval it remembers: it passes
#define DEVICE_INTERVAL 0xd8   // on only another one

// One script instruction that sets a variable to a constant: op, variable, 32-bit value
typedef struct { uint32_t at; uint8_t op, var; uint32_t was; } Const;
enum { INT = 0x24, FLT = 0x26 };
#define F3 0x40400000u
#define F2 0x40000000u

typedef struct { Const sx, sy, w, h, dw, dh; } Mode;   // divisors, the upscaled picture's size, the display's
static const Mode kModes[] = {
    {{0xd11b8, FLT, 6, F2}, {0xd11bf, FLT, 5, F2}, {0xd11d2, INT, 72, 1920}, {0xd11d9, INT, 73, 1080}, {0xd11e0, INT, 74, 1920}, {0xd11e7, INT, 75, 1080}},   // performance
    {{0xd1203, FLT, 6, F2}, {0xd120a, FLT, 5, F2}, {0xd121d, INT, 72, 1600}, {0xd1224, INT, 73, 900}, {0xd11e0, INT, 74, 1920}, {0xd11e7, INT, 75, 1080}},    // the same, split screen
    {{0xd123e, FLT, 6, F3}, {0xd1245, FLT, 5, F3}, {0xd1258, INT, 72, 2560}, {0xd125f, INT, 73, 1440}, {0xd1266, INT, 74, 2560}, {0xd126d, INT, 75, 1440}},   // balanced
    {{0xd1333, FLT, 6, F3}, {0xd133a, FLT, 5, F3}, {0xd1307, INT, 72, 1920}, {0xd130e, INT, 73, 1080}, {0xd1315, INT, 74, 3840}, {0xd131c, INT, 75, 2160}},   // quality
    {{0xd13c6, FLT, 6, F3}, {0xd13cd, FLT, 5, F3}, {0xd13e0, INT, 72, 3840}, {0xd13e7, INT, 73, 2160}, {0xd13ee, INT, 74, 3840}, {0xd13f5, INT, 75, 2160}},   // ultra_quality
};
enum { NMODES = sizeof kModes / sizeof *kModes };
static const Const kSkipOff = {0xd0fe6, INT, 78, 0}, kSkipUltra = {0xd1401, INT, 78, 1};

// The branch that passes over the whole set-up while no setting changed: jz v0 -> end
#define UNCHANGED 0xd0fa1u
static const uint8_t kUnchanged[5] = {0x07, 0x00, 0x00, 0x59, 0x08}, kAlways[5] = {0x07, 0x00, 0x00, 0x05, 0x00};
// quality works out its sizes from other numbers after setting them: jmp to its end instead
#define QUALITY_MATHS 0xd134du
static const uint8_t kQualityMaths[7] = {0x26, 0x50, 0x00, 0x00, 0x00, 0x00, 0x40}, kQualitySkip[3] = {0x05, 0x66, 0x00};

// The Graphics row (mainMenu.vm)
#define ROW_PRESS 0x2834cu        // what A on the row runs
#define STR_INTERVAL 0x3b5f8u     // its hash, then "CGameEngine::SetPresentInterval(int)"
#define PANEL_CODE 0x28d7bu       // room of the note that is left out: the PANEL marker's code
#define ROW_TEXT 0x41c28u         // the modes' descriptions: the panel's text goes over them
#define ROW_TEXT_END 0x41f00u
#define ROW_NAME_LEN 16           // the first bytes of that room: the row's value
static const uint32_t kPanel[] = {0x28b4a, 0x28b5f, 0x28baa, 0x28bbf, 0x28be7, 0x28bfc, 0x28c11};   // pushes of a description

static struct {
    uint8_t *base;      // where scripts.vma's first byte would be for the module written to: the file as it loads, then
                        // the game's own copy of one module (it copies each out of the file and runs that)
    uint8_t *main, *menu;   // the same for its copies of main.vm and mainMenu.vm; NULL until each has run
    uint64_t saved;     // where the script keeps the address of its saved data
    int applied, forced;
    unsigned seen;      // cfg_version of the last write
    int lines;          // the window's, for the automatic resolution
} V;
static _Atomic int set_up;       // the game ran its set-up since `forced`
static GameVideo now_set;

static int same(uint32_t at, const void *want, size_t n) { return !memcmp(V.base + at, want, n); }
static int is_const(const Const *k) {
    const uint8_t *p = V.base + k->at;
    uint32_t v;
    memcpy(&v, p + 3, 4);
    return p[0] == k->op && p[1] == k->var && p[2] == 0 && v == k->was;
}
static void put32(uint32_t at, uint32_t v) { memcpy(V.base + at, &v, 4); }
static void put_const(const Const *k, uint32_t v) { put32(k->at + 3, v); }
static uint32_t bits(float f) { uint32_t v; memcpy(&v, &f, 4); return v; }

static int is_push(uint32_t at, uint32_t v) { return V.base[at] == 0x09 && !memcmp(V.base + at + 1, &v, 4); }

static int known_script(void) {
    if (!is_push(PUSH_ONCE, 1) || !is_push(PUSH_TWICE, 2) || !same(UNCHANGED, kUnchanged, 5) || !same(QUALITY_MATHS, kQualityMaths, 7)) return 0;
    if (!is_const(&kSkipOff) || !is_const(&kSkipUltra)) return 0;
    for (int m = 0; m < NMODES; m++)
        for (const Const *k = &kModes[m].sx; k <= &kModes[m].dh; k++)
            if (!is_const(k)) return 0;
    if (V.base[ROW_PRESS] != 0x2e || strcmp((char *)V.base + STR_INTERVAL + 2, "CGameEngine::SetPresentInterval(int)")) return 0;
    for (size_t i = 0; i < sizeof kPanel / sizeof *kPanel; i++)
        if (V.base[kPanel[i]] != 0x0c) return 0;
    return V.base[0x28e8c] == 0x21 && V.base[0x28eb3] == 0x12 && V.base[0x28c33] == 0x08;
}

// What the picture's `full` lines (or columns) are divided by for `want` of them. The game divides, cuts to a whole
// number, multiplies back and cuts again; the upscaled picture is whole only with a divisor that gives both back.
static float divisor(int full, int want) {
    for (int n = want; n <= full; n++) {
        uint32_t near = bits((float)full / (float)n);
        for (int d = 0; d < 9; d++) {
            uint32_t v = near + (uint32_t)(d & 1 ? (d + 1) / 2 : -(d / 2));
            float s;
            memcpy(&s, &v, 4);
            volatile float cut = (float)full / s, back = (float)(int)cut * s;
            if ((int)cut == n && (int)back == full) return s;
        }
    }
    return 1;
}

static int output_lines(void) {
    int lines = atoi(cfg_value("FZFR_RESOLUTION"));   // "auto": 0
    if (lines >= 360 && lines <= 2160) return lines;
    int window = gfx_window_lines();
    return !window || window > 1440 ? 2160 : window > 1080 ? 1440 : window > 720 ? 1080 : 720;
}

// The share of each axis the 3D picture has before the upscaler, by the names its makers give
static double render_share(const char *q) {
    return !strcmp(q, "native") ? 1 : !strcmp(q, "quality") ? 1 / 1.5 : !strcmp(q, "balanced") ? 1 / 1.7
         : !strcmp(q, "performance") ? 0.5 : 1 / 3.0;
}

// RenderMode of the scripts: 2 performance, 3 balanced, 4 quality, 5 ultra_quality
static int graphics_mode(void) {
    const char *q = cfg_value("FZFR_QUALITY");
    return !strcmp(q, "low") ? 2 : !strcmp(q, "medium") ? 3 : !strcmp(q, "high") ? 4 : 5;
}

// The text of the Options page: the row's value, and the panel's lines
static void write_row_text(const GameVideo *g) {
    static const char *const quality[] = {"Low", "Medium", "High", "Ultra"};
    const char *t = cfg_value("FZFR_TEMPORAL");
    const char *up = !strcmp(t, "fsr3") ? "AMD FSR 3.1" : !strcmp(t, "fsr4") ? "AMD FSR 4" : !strcmp(t, "dlss") ? "NVIDIA DLSS" : "Off";
    char text[ROW_TEXT_END - ROW_TEXT - ROW_NAME_LEN];
    int n = snprintf(text, sizeof text,
                     "\xe2\x80\xa2 Output %d x %d\n\xe2\x80\xa2 Render %d x %d\n\xe2\x80\xa2 Upscaler: %s\n"
                     "\xe2\x80\xa2 Quality: %s\n\xe2\x80\xa2 %d fps\n\n<q0.75>Press A to change</q>",
                     g->out_w, g->out_h, g->render_w, g->render_h, up, quality[g->mode - 2], g->fps);
    if (n < 0 || n >= (int)sizeof text) return;
    memcpy(V.base + ROW_TEXT + ROW_NAME_LEN, text, (size_t)n + 1);
}

// Code written over the game's may end inside one of its instructions: the rest of that one becomes returns nothing
// reaches. The game's loader reads a module from end to end to link it, one instruction after another, and what is left
// of a cut one reads as others: the end of the code, so that the rest is linked only as it runs, or one it never leaves.
static void put_code(uint32_t at, const void *code, size_t n, uint32_t next) {
    memcpy(V.base + at, code, n);
    memset(V.base + at + n, 0x18, next - at - n);
}

static void patch_row(void) {
    uint8_t *b = V.base;
    static const char name[ROW_NAME_LEN] = "pc settings";
    memcpy(b + ROW_TEXT, name, sizeof name);
    // A: SetPresentInterval(OPEN_MENU) in the place of saving the mode and going back
    // Then the menu's input is turned on again, `this.menu.input.enabled = 1`: the game turns it off at every press of a
    // row, and only the page it expects to go to next turned it on, so the page was deaf once our menu closed.
    uint8_t press[] = {0x09, OPEN_MENU, 0, 0, 0, 0x0b, 0x1c, 0, 0, 0, 0, 0, 0, 0, 0,
                       0x24, 0, 0, 1, 0, 0, 0,           // v0 = 1
                       0x2e, 0xfc, 0xff, 1, 0, 40, 0,    // v1 = this->menu
                       0x2e, 1, 0, 3, 0, 48, 0,          // v3 = v1->input
                       0x31, 0, 0, 3, 0, 20, 0,          // v3->enabled = v0
                       0x18};
    uint32_t to_name = STR_INTERVAL - (ROW_PRESS + 6);
    memcpy(press + 7, &to_name, 4);
    put_code(ROW_PRESS, press, sizeof press, 0x2837c);
    // left and right have nothing to choose: the row's range is its one value
    static const uint8_t cur_max[] = {0x31, 2, 0, 11, 0, 20, 0}, cur_min[] = {0x31, 2, 0, 11, 0, 16, 0, 0x05, 0x26, 0};
    memcpy(b + 0x2849a, cur_max, sizeof cur_max);
    put_code(0x284a1, cur_min, sizeof cur_min, 0x284af);
    // the row's value: the text it starts from instead of the mode's name
    put32(0x28e8c + 3, ROW_TEXT - 0x28e8c - 2);
    b[0x28eb3 + 1] = 1;
    // the panel: the same name under its heading, our lines, no note about multiplayer
    uint8_t sub[] = {0x21, 1, 0, 0, 0, 0, 0, 0x05, 0x41, 0x01};   // 0x28c3a -> PANEL_CODE
    uint32_t to_text = ROW_TEXT - 0x28c33 - 2;
    memcpy(sub + 3, &to_text, 4);
    put_code(0x28c33, sub, sizeof sub, 0x28c42);
    for (size_t i = 0; i < sizeof kPanel / sizeof *kPanel; i++)
        put32(kPanel[i] + 1, ROW_TEXT + ROW_NAME_LEN - kPanel[i] - 2);
    static const uint8_t no_note[] = {0x05, 0xb0, 0x00};   // 0x28d78 -> 0x28e28
    memcpy(b + 0x28d78, no_note, sizeof no_note);
    // in the note's room: SetPresentInterval(PANEL), then back to 0x28c48
    uint8_t panel[] = {0x09, PANEL, 0, 0, 0, 0x0b, 0x1c, 0, 0, 0, 0, 0, 0, 0, 0, 0x05, 0xbe, 0xfe};
    to_name = STR_INTERVAL - CALL_PANEL;
    memcpy(panel + 7, &to_name, 4);
    put_code(PANEL_CODE, panel, sizeof panel, 0x28d90);
}

static GameVideo wanted(float *sx, float *sy) {
    GameVideo g = {.mode = graphics_mode(), .fps = atoi(cfg_value("FZFR_FPS")) == 30 ? 30 : 60};
    g.out_h = output_lines(), g.out_w = g.out_h * 16 / 9;
    double share = render_share(cfg_value("FZFR_TEMPORAL_QUALITY"));
    *sx = divisor(g.out_w, (int)(g.out_w * share + 0.5)), *sy = divisor(g.out_h, (int)(g.out_h * share + 0.5));
    g.render_w = (int)((float)g.out_w / *sx), g.render_h = (int)((float)g.out_h / *sy);
    return g;
}

static void write_modes(const GameVideo *g, float sx, float sy) {
    for (int m = 0; m < NMODES; m++) {
        const Mode *k = &kModes[m];
        put_const(&k->sx, bits(sx)), put_const(&k->sy, bits(sy));
        put_const(&k->w, (uint32_t)g->out_w), put_const(&k->h, (uint32_t)g->out_h);
        put_const(&k->dw, (uint32_t)g->out_w), put_const(&k->dh, (uint32_t)g->out_h);
    }
    put_const(&kSkipOff, g->fps == 30), put_const(&kSkipUltra, g->fps == 30);
}

// The settings to the running scripts; the game sets its picture up again when they differ from the last
static void apply(void) {
    float sx, sy;
    GameVideo g = wanted(&sx, &sy);
    if (V.menu) V.base = V.menu, write_row_text(&g);
    if (!V.main) return;
    V.base = V.main;
    write_modes(&g, sx, sy);
    uint64_t data = *(uint64_t *)(uintptr_t)V.saved;
    if (data) *(int32_t *)(uintptr_t)(data + 16) = g.mode;   // sSavedata.renderModeConsole
    if (V.applied && !memcmp(&g, &now_set, sizeof g)) return;
    now_set = g, V.applied = 1;
    atomic_store(&set_up, 0);
    memcpy(V.base + UNCHANGED, kAlways, sizeof kAlways), V.forced = 1;
    rt_log("video: output %dx%d, 3D picture %dx%d, quality %s, %d fps", g.out_w, g.out_h, g.render_w, g.render_h,
           cfg_value("FZFR_QUALITY"), g.fps);
}

void game_video_file(void *data, uint64_t offset, uint64_t size) {
    static _Atomic int done;
    if (offset || size != SCRIPTS_SIZE || memcmp(data, "SHN!", 4) || atomic_exchange(&done, 1)) return;   // read in one piece
    V.base = data;
    if (!known_script()) {
        rt_log("video: the game's scripts are not the known ones: its own Graphics option stays");
        return;
    }
#ifdef FZFR_DEBUG
    // Keep the camera and HUD on the local ship and let the game's AI drive it.
    // sVehicle::updateStats copies sVehicle::isBot() into sPlayerStats.isBot on each update.
    const char *bot = getenv("FZFR_DEBUG_FOLLOW_AI");
    if (bot && !strcmp(bot, "1")) {
        static const uint8_t returns[] = {0x24, 0xfa, 0xff, 1, 0, 0, 0, 0x18, 5, 11, 0,
                                          0x24, 0xfa, 0xff, 0, 0, 0, 0, 0x18};
        const uint32_t at = 0x901b1;
        if (same(at, returns, sizeof returns)) {
            V.base[at + 14] = 1;  // sVehicle::isBot false return -> true
            rt_log("debug: following an AI-driven ship");
        } else {
            rt_log("debug: unknown vehicle script, AI driving disabled");
        }
    }
#endif
    float sx, sy;
    now_set = wanted(&sx, &sy);
    write_modes(&now_set, sx, sy);
    put_code(QUALITY_MATHS, kQualitySkip, sizeof kQualitySkip, QUALITY_MATHS + sizeof kQualityMaths);
    put32(PUSH_ONCE + 1, ONCE), put32(PUSH_TWICE + 1, TWICE);
    patch_row();
    write_row_text(&now_set);
    V.lines = gfx_window_lines();
    rt_log("video: the game's Graphics option is the PC settings");
}

// The module whose interpreter is at the call `at` (an offset in the file) now
static uint8_t *module_at(const Cpu *c, uint32_t at) {
    return (uint8_t *)(uintptr_t)(*(const uint64_t *)(uintptr_t)(c->x[29] - 8) - at);
}

int game_video_interval(Cpu *c, int interval) {
    if (interval < PANEL || interval > TWICE) return interval;
    *(int32_t *)(uintptr_t)(c->x[0] - DEVICE_WINDOW + DEVICE_INTERVAL) = 0;   // the next marker comes through too
    if (interval == OPEN_MENU || interval == PANEL) {
        V.menu = module_at(c, interval == PANEL ? CALL_PANEL : CALL_MENU);
        if (interval == OPEN_MENU) menu_open_graphics();
        return 0;
    }
    if (!V.main) {
        uint64_t top = *(const uint64_t *)(uintptr_t)c->x[25], vars = *(const uint64_t *)(uintptr_t)c->x[24];
        int64_t at = (int64_t)top - *(const int32_t *)(uintptr_t)c->x[23] - SAVED_VAR;
        V.saved = *(const uint64_t *)(uintptr_t)(vars + (uint64_t)(at * 4));
        V.main = module_at(c, interval == ONCE ? CALL_ONCE : CALL_TWICE);
        V.seen = cfg_version() - 1;   // the saved mode, and what changed since the file, at the next present
    }
    atomic_store(&set_up, 1);
    return interval == ONCE ? 1 : 2;
}

void game_video_present(void) {
    if (!V.main) return;
    if (V.forced && atomic_load(&set_up)) memcpy(V.main + UNCHANGED, kUnchanged, sizeof kUnchanged), V.forced = 0;
    unsigned v = cfg_version();
    int lines = gfx_window_lines();
    if (v == V.seen && lines == V.lines) return;
    V.seen = v, V.lines = lines;
    apply();
}

// The game's pool of reusable textures is about to take one back: pool is its array of {kind, texture, frames left}, +8
// the entries, +16 their size in bytes (returned: what the replaced instruction loads). An entry of the same texture is
// taken out first.
static uint64_t give_back(uint64_t pool, uint64_t texture) {
    typedef struct { uint32_t kind, pad; uint64_t texture; uint32_t frames, pad2; } Entry;
    Entry *e = *(Entry **)(uintptr_t)(pool + 8);
    uint64_t *bytes = (uint64_t *)(uintptr_t)(pool + 16);
    size_t n = *bytes / sizeof *e;
    for (size_t i = 0; i < n;) {
        if (e[i].texture == texture) e[i] = e[--n];
        else i++;
    }
    return *bytes = n * sizeof *e;
}

static void host_give_back(Cpu *c) { c->x[8] = give_back(c->x[21], c->x[19]); }
static void host_give_back_target(Cpu *c) { c->x[8] = give_back(c->x[19], c->x[22]); }

static void host_frame_skip(Cpu *c) {
    uint8_t *timer = (uint8_t *)(uintptr_t)c->x[19];
    *(uint32_t *)(timer + 0x68) = frame_step_draw(*(uint32_t *)(timer + 0x64), (uint32_t)c->x[8]);
}

void game_video_hosts(uint64_t page) {
    rt_register_host(page + 0x100, host_give_back);
    rt_register_host(page + 0x110, host_give_back_target);
    rt_register_host(page + 0x120, host_frame_skip);
}

int game_video_render_size(const char *quality, int *w, int *h) {
    double share = render_share(quality);
    int lines = output_lines();
    *w = (int)(lines * 16 / 9 * share + 0.5), *h = (int)(lines * share + 0.5);
    return gfx_window_lines() > 0 || atoi(cfg_value("FZFR_RESOLUTION")) > 0;
}

GameVideo game_video_now(void) { return now_set; }
