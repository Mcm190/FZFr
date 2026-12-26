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
#include "achievements.h"
#include "cfg.h"
#include "cpu.h"
#include "gamelib.h"
#include "gfx.h"
#include "host.h"
#include "menu.h"
#include "game_video.h"
#include "race_stats.h"
#include "achievement_save.h"

#include <math.h>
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
#define CALL_AFLOAT 0x79e88u   // sVehicle::keepAfloat's push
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
// gDt, the time of one update, which most of the scripts count with: set once, then kept in a loop (main.vm)
static const Const kDt = {0xc8bb9, FLT, 5, 0x3c888889};
#define DT_LOOP 0xc8c1du   // jmp to the loop's start: to kDt instead, to read it again every update
static const uint8_t kDtLoop[5] = {0x05, 0xae, 0xff, 0x18, 0x04}, kDtAgain[3] = {0x05, 0x9c, 0xff};

// What the scripts do by a fixed amount at every update, sized for 60 of them, and the amount at 120 that comes to the same
// after two: the root of a share that stays, 1 - sqrt(1 - t) for a blend by t. First the ship's, whose module is found as it
// runs (host_impulse); the others follow a change of FZFR_FPS at the next start.
enum { SHIP_STEPS = 17 };
static const struct { Const k; float fast; } kSteps[] = {
    {{0x79b09, FLT, 0, 0x3d4ccccd}, 0.0253206f},   // 0.05, what the steering loses while it is held (sVehicle::steer)
    {{0x6d622, FLT, 1, 0x3f4ccccd}, 0.8944272f},   // 0.8, the ship's turn along a wall (alignShip)
    {{0x6d5fa, FLT, 2, 0x3f000000}, 0.25f},        // at most half a degree of that turn
    {{0x6f7d7, FLT, 20, 0x3f666666}, 0.9486833f},  // 0.9, its bob on landing (fakeJump)
    {{0x6f7de, FLT, 19, 0x3c23d70a}, 0.0050126f},  // a blend by 0.01 there
    {{0x72fe8, FLT, 0, 0x3dcccccd}, 0.0513167f},   // blends of its up towards the track's in the air (processInAir)
    {{0x73487, FLT, 0, 0x3ca3d70a}, 0.0100505f},
    {{0x72c11, FLT, 56, 0x3d4ccccd}, 0.0253206f},
    {{0x730fd, FLT, 0, 0x3f733333}, 0.9746794f},   // 0.95, its speed high above the track
    {{0x7b166, FLT, 118, 0x3dcccccd}, 0.0513167f}, // the distance to the ground (getGroundNormal)
    {{0x7b655, FLT, 5, 0x3f666666}, 0.9237007f},   // the ground's normal, a spring: see kSpring
    {{0x7a6ee, FLT, 0, 0x3dcccccd}, 0.0256584f},   // the same spring (getGroundNormal_old)
    {{0x7a73a, FLT, 5, 0x3f666666}, 0.9237007f},
    {{0x7af9b, FLT, 0, 0x3dcccccd}, 0.0513167f},   // getGroundNormalEx
    {{0x8094c, FLT, 30, 0x3dcccccd}, 0.0513167f},  // the pull along a boost pad's curve (followEnergyPad)
    {{0x9083e, FLT, 1, 0x3f733333}, 0.9746794f},   // another player's ship catching up (receiveTransMessage)
    {{0x6ff61, INT, 1, 3}, 6},                     // the ship's state goes to the others every third update (sendTransMessage)
    {{0xb5cef, FLT, 33, 0x3e99999a}, 0.1633400f},  // the camera's turn after the ship, a blend by 0.3 (sIngameCam::calcRot)
    {{0xb4cf9, FLT, 0, 0x3d4ccccd}, 0.025f},       // the camera's drop in a jump (followProcess)
    {{0xb4eb1, FLT, 3, 0x3f666666}, 0.9486833f},   // its shake
    {{0x14cd08, FLT, 26, 0x3f7ae148}, 0.9899495f}, // confetti
    {{0x186ddd, FLT, 24, 0x3f733333}, 0.9746794f}, // the coins' fall
    {{0x1aff15, FLT, 13, 0x3f4ccccd}, 0.8944272f}, // a collected coin (sCollectFx)
    {{0x1affc1, FLT, 1, 0x3f666666}, 0.9486833f},
    {{0x20879d, FLT, 25, 0x3f8147ae}, 1.0049876f}, // the wipe between screens grows
    {{0x2549dd, FLT, 1, 0x3f733333}, 0.9746794f},  // the desert whale
};
enum { NSTEPS = sizeof kSteps / sizeof *kSteps };

// getGroundNormal's spring: speed = blend(speed, distance, 0.1), normal += speed, speed *= 0.9. At 120 the speed is per
// 1/120 s, half as large: it takes half as much of the distance, and keeps what is left of 0.9 (kSteps). The 0.1 is also the
// ground distance's blend, so the spring gets its own: in place of loading a pointer again that v1 already holds.
#define SPRING 0x7b610u
static const uint8_t kSpring[16] = {0x81, 4, 0, 9, 0, 118, 0, 12, 0, 0x38, 0xfc, 0xff, 119, 0, 1, 0},
                     kSpringFast[16] = {0x26, 118, 0, 0x91, 0x31, 0xd2, 0x3c, 0x81, 4, 0, 9, 0, 118, 0, 12, 0};   // 0.0256584

// The shadow maps' size (shadowMap.vm). The scripts halve it when the GPU load they read is high: by a share that goes to
// 0.5 from 90 to 100 % (sShadowCam::sGpuMul), or past 95 % until it is under 85 (resetSize). Until 1.0.12 the load read as
// infinite, so every PC had the half: 2048 lines at Ultra, where the console's are 4096. They cost 1.1 ms of GPU work in place
// of 0.35 (RX 9070 XT, Cuevas del Sol, #12). FZFR_SHADOW_SIZE=half, the default: lines any load is over, and
// the share starts there. console: the scripts as they are.
static const struct { Const k; float half; } kShadowHalf[] = {
    {{0x16c6e0, FLT, 0, 0x42c80000}, -1}, {{0x16c6e7, FLT, 1, 0x42b40000}, -2}, {{0x16c75a, FLT, 0, 0x3f800000}, 0.5f},
    {{0x16caa3, FLT, 0, 0x42be0000}, -1}, {{0x16cabd, FLT, 0, 0x42aa0000}, -2},
};
enum { NSHADOW = sizeof kShadowHalf / sizeof *kShadowHalf };

// The console path in sShadowCam::resetSize scales the base height by the GPU load factor
// and copies it to width. Double uses height + height before rounding, independent of load.
static const uint8_t kScaleShadow[] = {0x47, 1, 0, 12, 0, 0, 0}, kDoubleShadow[] = {0x41, 1, 0, 1, 0, 0, 0};
#define SCALE_SHADOW 0x16ca3du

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
    int width;          // its columns, for FZFR_ASPECT=window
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
    if (!is_const(&kDt) || !same(DT_LOOP, kDtLoop, 5)) return 0;
    if (!is_const(&kSkipOff) || !is_const(&kSkipUltra)) return 0;
    for (int m = 0; m < NMODES; m++)
        for (const Const *k = &kModes[m].sx; k <= &kModes[m].dh; k++)
            if (!is_const(k)) return 0;
    for (int i = 0; i < NSTEPS; i++)
        if (!is_const(&kSteps[i].k)) return 0;
    for (int i = 0; i < NSHADOW; i++)
        if (!is_const(&kShadowHalf[i].k)) return 0;
    if (!same(SCALE_SHADOW, kScaleShadow, sizeof kScaleShadow)) return 0;
    if (!same(SPRING, kSpring, sizeof kSpring)) return 0;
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

// Whether a set of the code patches (recomp/patches-fastfusion.txt) is on
static int patched(const char *set) {
    const RtGame *g = rt_game();
    for (int i = 0; i < g->npatch_sets; i++)
        if (!strcmp(g->patch_sets[i].name, set)) return g->patch_on[i];
    return 0;
}

// The output's columns for its lines: 16:9 or FZFR_ASPECT's wider shape, in eights
int game_video_columns(int lines) {
    const char *a = cfg_value("FZFR_ASPECT");
    double shape = 16 / 9.0;
    int w = 0, h = 0;
    if (!strcmp(a, "window") ? gfx_window_shape(&w, &h) : sscanf(a, "%d:%d", &w, &h) == 2)
        if (w > 0 && h > 0) shape = (double)w / h;
    if (shape < 16 / 9.0 * 1.005 || !patched("wide")) return lines * 16 / 9;   // the game's 2D needs all of its 16:9
    if (shape > 32 / 9.0) shape = 32 / 9.0;
    return (int)(lines * shape / 8 + 0.5) * 8;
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
    GameVideo g = {.mode = graphics_mode(), .fps = atoi(cfg_value("FZFR_FPS"))};
    if (g.fps != 30 && (g.fps != 120 || !patched("frameskip") || !patched("rate"))) g.fps = 60;
    g.out_h = output_lines(), g.out_w = game_video_columns(g.out_h);
    double share = render_share(cfg_value("FZFR_TEMPORAL_QUALITY"));
    *sx = divisor(g.out_w, (int)(g.out_w * share + 0.5)), *sy = divisor(g.out_h, (int)(g.out_h * share + 0.5));
    g.render_w = (int)((float)g.out_w / *sx), g.render_h = (int)((float)g.out_h / *sy);
    return g;
}

// The game's updates a second: 60, also when it draws every second one (30 fps), or 120
static _Atomic int rate = 60;
int game_rate(void) { return atomic_load_explicit(&rate, memory_order_relaxed); }

static void write_modes(const GameVideo *g, float sx, float sy) {
    for (int m = 0; m < NMODES; m++) {
        const Mode *k = &kModes[m];
        put_const(&k->sx, bits(sx)), put_const(&k->sy, bits(sy));
        put_const(&k->w, (uint32_t)g->out_w), put_const(&k->h, (uint32_t)g->out_h);
        put_const(&k->dw, (uint32_t)g->out_w), put_const(&k->dh, (uint32_t)g->out_h);
    }
    put_const(&kSkipOff, g->fps == 30), put_const(&kSkipUltra, g->fps == 30);
    atomic_store(&rate, g->fps == 120 ? 120 : 60);
    put_const(&kDt, bits(1.0f / (float)game_rate()));
}

// kSteps[0..n) for the rate, in the module whose file offset 0 is at base
static void write_steps(uint8_t *base, int n) {
    int fast = game_rate() == 120;
    for (int i = 0; i < n; i++) {
        const Const *k = &kSteps[i].k;
        if (base[k->at] != k->op || base[k->at + 1] != k->var) return;
    }
    for (int i = 0; i < n; i++) {
        const Const *k = &kSteps[i].k;
        uint32_t v = !fast ? k->was : k->op == INT ? (uint32_t)kSteps[i].fast : bits(kSteps[i].fast);
        memcpy(base + k->at + 3, &v, 4);
    }
    memcpy(base + SPRING, fast ? kSpringFast : kSpring, sizeof kSpring);
}

// How much wider than 16:9 the output is: 1 at 16:9. Read by the game's threads as they set cameras up.
static _Atomic float wide = 1;
static void shape_changed(const GameVideo *g) {
    float k = (float)g->out_w * 9 / ((float)g->out_h * 16);
    if (k < 1.005f) k = 1;
    atomic_store(&wide, k);
    gfx_aspect_set(k > 1 ? (float)g->out_w / (float)g->out_h : 0);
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
    shape_changed(&g);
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
    achievement_benchmarks(data, size);
    achievements_start();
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
    shape_changed(&now_set);
    write_modes(&now_set, sx, sy);
    put_code(QUALITY_MATHS, kQualitySkip, sizeof kQualitySkip, QUALITY_MATHS + sizeof kQualityMaths);
    put32(PUSH_ONCE + 1, ONCE), put32(PUSH_TWICE + 1, TWICE);
    write_steps(V.base, NSTEPS);
    if (!strcmp(cfg_value("FZFR_SHADOW_SIZE"), "half"))
        for (int i = 0; i < NSHADOW; i++) put_const(&kShadowHalf[i].k, bits(kShadowHalf[i].half));
    else if (!strcmp(cfg_value("FZFR_SHADOW_SIZE"), "double"))
        memcpy(V.base + SCALE_SHADOW, kDoubleShadow, sizeof kDoubleShadow);
    memcpy(V.base + DT_LOOP, kDtAgain, sizeof kDtAgain);
    patch_row();
    write_row_text(&now_set);
    gfx_window_shape(&V.width, &V.lines);
    rt_log("video: the game's Graphics option is the PC settings");
}

// The module whose interpreter is at the call `at` (an offset in the file) now
static uint8_t *module_at(const Cpu *c, uint32_t at) {
    return (uint8_t *)(uintptr_t)(*(const uint64_t *)(uintptr_t)(c->x[29] - 8) - at);
}

int game_video_interval(Cpu *c, int interval, int now) {
    if (interval < PANEL || interval > TWICE) return interval;
    // The device keeps the interval in effect, not the marker, so the next marker comes through too. The engine also
    // divides its GPU load by it (CGameEngine::GetGpuPercent): a 0 there read as an infinite load, and the scripts'
    // sGpuLodMul cut the distances of every track's trees and rocks to its least, 0.3 of the console's (#10).
    int32_t *kept = (int32_t *)(uintptr_t)(c->x[0] - DEVICE_WINDOW + DEVICE_INTERVAL);
    if (interval == OPEN_MENU || interval == PANEL) {
        *kept = now > 0 ? now : 1;
        V.menu = module_at(c, interval == PANEL ? CALL_PANEL : CALL_MENU);
        if (interval == OPEN_MENU) menu_open_graphics();
        return 0;
    }
    *kept = interval == ONCE ? 1 : 2;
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
    rt_patches_follow_cfg();   // the Vignette, Chromatic aberration and Motion blur rows (patches.c)
    if (!V.main) return;
    uint64_t save = *(const uint64_t *)(uintptr_t)V.saved;
    achievements_present(save ? *(const int32_t *)(uintptr_t)(save + 24) : 0);   // sSavedata.coins
    race_stats_present(V.main);
    if (V.forced && atomic_load(&set_up)) memcpy(V.main + UNCHANGED, kUnchanged, sizeof kUnchanged), V.forced = 0;
    unsigned v = cfg_version();
    int lines = 0, width = 0;
    gfx_window_shape(&width, &lines);
    if (v == V.seen && lines == V.lines && width == V.width) return;
    V.seen = v, V.lines = lines, V.width = width;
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

// ---- ultrawide: the 2D cameras
// ComCamera's fields, and a gfx::FrameBuffer's colour buffer's size
#define CAM_NAME 0x10
#define CAM_FRAMEBUFFER 0xa0
#define COLOR_WIDTH 0x88

// What a camera's width grows by: the output's, when it draws on the game's own frame buffer or on one of its shape (not
// on a texture: portraits, logos, shadows, the map)
static float camera_wide(uint64_t cam) {
    float k = atomic_load_explicit(&wide, memory_order_relaxed);
    if (k == 1) return 1;
    const uint64_t *fb = *(const uint64_t *const *)(uintptr_t)(cam + CAM_FRAMEBUFFER);
    if (!fb) return k;
    if (!fb[0]) return 1;
    const int32_t *size = (const int32_t *)(uintptr_t)(fb[0] + COLOR_WIDTH);
    if (size[0] <= 0 || size[1] <= 0) return 1;
    float shape = (float)size[0] * 9 / ((float)size[1] * 16);
    return shape > k * 0.99f && shape < k * 1.01f ? k : 1;
}

// The cameras that cover an ultrawide output: the wipes between screens, a model of 1920 x 1080 with the last picture on
// it, and those in units of the whole picture (the split screen's composite)
static int camera_covers(uint64_t cam, float half_width) {
    const char *name = *(const char *const *)(uintptr_t)(cam + CAM_NAME);
    return half_width <= 1 || (name && !strcmp(name, "orthoTransitionCam"));
}

static float lane(const Cpu *c, int r) { float f; memcpy(&f, &c->v[r], 4); return f; }
static void set_lane(Cpu *c, int r, float f) { memcpy(&c->v[r], &f, 4); }

// ComCamera sets its orthographic projection: x19 the camera, s4 and s6 its right and left edges. Wider edges keep its
// 1920 x 1080 units square and in the middle.
static void host_ortho(Cpu *c) {
    float k = camera_wide(c->x[19]);
#ifdef FZFR_DEBUG
    static _Atomic uint64_t seen[64];
    uint64_t name = *(const uint64_t *)(uintptr_t)(c->x[19] + CAM_NAME);
    for (int i = 0; k != 1 && name && i < 64; i++) {
        uint64_t was = 0;
        if (atomic_compare_exchange_strong(&seen[i], &was, name)) {
            rt_log("debug: 2D camera %s: half width %.0f, half height %.0f, %s", (const char *)(uintptr_t)name, lane(c, 4),
                   lane(c, 3), camera_covers(c->x[19], lane(c, 4)) ? "covers" : "fitted");
            break;
        }
        if (was == name) break;
    }
#endif
    if (k == 1 || camera_covers(c->x[19], lane(c, 4))) return;
    set_lane(c, 4, lane(c, 4) * k), set_lane(c, 6, lane(c, 6) * k);
}

// x of a point on the screen, -1 to 1: x8 the camera, s0 x. The name tags multiply it by half of 1920.
static void host_screen_x(Cpu *c) {
    float k = camera_wide(c->x[8]);
    if (k != 1) set_lane(c, 0, lane(c, 0) * k);
}

// A quad or a line of the 2D, s0 and s3 its x: one from edge to edge (the menus' backdrops, the fades) reaches the output's
static void host_backdrop(Cpu *c) {
    float k = atomic_load_explicit(&wide, memory_order_relaxed), a = lane(c, 0), b = lane(c, 3);
    if (k == 1 || !((a <= -960 && b >= 960) || (b <= -960 && a >= 960))) return;
    set_lane(c, 0, a * k), set_lane(c, 3, b * k);
}

// The engine's device and its frame rate; its timer's rate and how fast its time goes (the crash's slow motion, the pause)
#define DEVICE 0x71beb8u
#define DEVICE_RATE 0x38
#define TIMER_RATE 0x60
#define TIMER_SPEED 0x1c
#define PATCH_PAGE 0x720000u
static uint64_t image;   // main's

// The engine's timer starts an update: s8 the rate it divides by next. Physics, animations and the engine's damping follow
// it. The scripts ask for 60 at every set-up.
static void host_frame_skip(Cpu *c) {
    uint8_t *timer = (uint8_t *)(uintptr_t)c->x[19];
    uint8_t *device = *(uint8_t **)(uintptr_t)(image + DEVICE);
    float fps = (float)game_rate();
    if (*(float *)(timer + TIMER_RATE) != fps) {
        rt_log("video: the game runs at %.0f updates a second", fps);
        *(float *)(device + DEVICE_RATE) = *(float *)(timer + TIMER_RATE) = fps;
        set_lane(c, 8, fps / *(float *)(timer + TIMER_SPEED));
    }
    *(uint32_t *)(timer + 0x68) = frame_step_draw(*(uint32_t *)(timer + 0x64), (uint32_t)c->x[8]);
}

// A script waits w9 frames: one is the next update, more is a time. Two or three is how the scripts wait for a picture:
// they switch a camera on, wait and switch it off. The track's static shadow map, all the shadow there is beyond the
// cascades' 120 units, is drawn this way once as a race loads (sStaticShadowMap::renderOneFrame), as are the terrain's
// height map and the ships' pictures. The updates of such a wait all draw: while the runtime caught up after slow
// pictures none of them might, and the far track stayed without shadow for the whole race (#17).
static void host_yield(Cpu *c) {
    race_stats_yield(c, V.main);
    int32_t n = (int32_t)c->x[9];
    if (n <= 1) return;
    int updates = n * (game_rate() / 60);
    if (n <= 3) frame_step_draw_next(updates - 1);   // the script goes on in the last one, before its picture
    c->x[9] = (uint32_t)updates;
}

// The share of its speed a ship keeps is for 1/60 s
static void host_damping(Cpu *c) {
    if (game_rate() != 120) return;
    set_lane(c, 8, sqrtf(lane(c, 8))), set_lane(c, 9, sqrtf(lane(c, 9))), set_lane(c, 0, sqrtf(lane(c, 0)));
}

// The scripts' pushes on a body. Some are made anew every update and were sized for 60 of them: what keeps a ship at its
// height (sVehicle::keepAfloat) and its control in the air (processInAir). A jump's push is made once and stays. The first
// call is told by the instructions before it, which put the three numbers on the stack, and gives the module for the others.
static void host_impulse(Cpu *c) {
    static const uint8_t afloat[] = {0x0e, 11, 0, 0x0e, 12, 0, 0x0e, 13, 0, 0x0f, 1, 0};
    static const uint32_t in_air[] = {0x73093, 0x73178, 0x7322b, 0x73533, 0x7379a, 0x737e9};
    static uint8_t *ship;   // sVehicle's module and the rate its steps are for
    static int ship_rate;
    uint8_t *call = *(uint8_t *const *)(uintptr_t)(c->x[29] - 8);
    int each = !memcmp(call - sizeof afloat, afloat, sizeof afloat);
    if (each && (ship != call - CALL_AFLOAT || ship_rate != game_rate())) {
        ship = call - CALL_AFLOAT, ship_rate = game_rate();
        write_steps(ship, SHIP_STEPS);
    }
    if (game_rate() != 120) return;
    for (size_t i = 0; i < sizeof in_air / sizeof *in_air; i++) each |= call == ship + in_air[i];
    for (int i = 0; each && i < 3; i++) set_lane(c, i, lane(c, i) * 0.5f);
}

void game_video_hosts(uint64_t page) {
    image = page - PATCH_PAGE;
    rt_register_host(page + 0x100, host_give_back);
    rt_register_host(page + 0x110, host_give_back_target);
    rt_register_host(page + 0x120, host_frame_skip);
    rt_register_host(page + 0x130, host_ortho);
    rt_register_host(page + 0x140, host_screen_x);
    rt_register_host(page + 0x150, host_backdrop);
    rt_register_host(page + 0x160, host_yield);
    rt_register_host(page + 0x170, host_damping);
    rt_register_host(page + 0x180, host_impulse);
}

int game_video_render_size(const char *quality, int *w, int *h) {
    double share = render_share(quality);
    int lines = output_lines();
    *w = (int)(game_video_columns(lines) * share + 0.5), *h = (int)(lines * share + 0.5);
    return gfx_window_lines() > 0 || atoi(cfg_value("FZFR_RESOLUTION")) > 0;
}

GameVideo game_video_now(void) { return now_set; }
