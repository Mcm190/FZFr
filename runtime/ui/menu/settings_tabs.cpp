// The settings pages: the tab bar (L / R or Q / E switch tabs) and the rows of each tab over the cfg settings (core/base/cfg.h),
// shared by the in-game menu (ui/menu/menu.cpp) and the start screen (ui/launcher/launcher.cpp). Split from menu.cpp, whose look
// follows SavageWindRecomp's runtime/ui/menu.mm (MIT); the rows are option_rows.cpp's.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>

#include <SDL3/SDL.h>

#include "imgui.h"
#include "ui/menu/binds_page.h"
#include "ui/menu/option_rows.h"
#include "ui/glyphs/glyphs.h"
#include "ui/menu/settings_tabs.h"
#include "ui/launcher/libs_fetch.h"

extern "C" {
#include "cfg.h"
#include "game_video.h"
#include "fs.h"
#include "gfx.h"
#include "hacks.h"
#include "input.h"
#include "input_map.h"
#include "platform/platform.h"
#include "sysinfo.h"
#include "ui/menu/menu.h"
#include "sdk/ov/ov_lanif.h"
#include "ui_text.h"
void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
}

// ---- the lists the Screen and General tabs build
enum { MAX_GPUS = 8 };
static char g_gpu_names[MAX_GPUS][VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
static int g_gpu_n = -1;   // -1: not listed yet
static uint32_t g_gpu_vram_mb[MAX_GPUS];   // the largest device-local heap, for Auto-set
static bool g_gpu_discrete[MAX_GPUS];
static bool g_gpu_nvidia[MAX_GPUS];   // DLSS's files are downloaded only for an NVIDIA card (its licence: theirs only)

// The Vulkan devices in vkEnumeratePhysicalDevices order, which FZFR_GPU_INDEX counts in (vk_device.c pick_device).
void settings_list_gpus(VkInstance inst) {
    if (g_gpu_n >= 0) return;
    VkPhysicalDevice pd[MAX_GPUS];
    uint32_t n = MAX_GPUS;
    if (vkEnumeratePhysicalDevices(inst, &n, pd) < 0) n = 0;   // VK_INCOMPLETE keeps the first MAX_GPUS
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceProperties p;
        vkGetPhysicalDeviceProperties(pd[i], &p);
        snprintf(g_gpu_names[i], sizeof g_gpu_names[i], "%s", p.deviceName);
        VkPhysicalDeviceMemoryProperties mp;
        vkGetPhysicalDeviceMemoryProperties(pd[i], &mp);
        uint64_t vram = 0;
        for (uint32_t h = 0; h < mp.memoryHeapCount; h++)
            if (mp.memoryHeaps[h].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT && mp.memoryHeaps[h].size > vram)
                vram = mp.memoryHeaps[h].size;
        g_gpu_vram_mb[i] = (uint32_t)(vram >> 20);
        g_gpu_discrete[i] = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU;
        g_gpu_nvidia[i] = p.vendorID == 0x10DE;
    }
    g_gpu_n = (int)n;
}

// Window sizes: the common 16:9 and 21:9 sizes that fit the monitor, the 1920x1080 default and the current size.
static const int kSizes[][2] = {{1280, 720}, {1366, 768}, {1600, 900}, {1920, 1080}, {2560, 1080}, {2560, 1440},
                                {3440, 1440}, {3200, 1800}, {3840, 2160}, {5120, 2160}, {5120, 2880}};
enum { MAX_SIZES = sizeof kSizes / sizeof *kSizes + 1 };

static void row_window_size(void) {
    int sz[MAX_SIZES][2], n = 0, mw = 0, mh = 0, cw = 0, ch = 0;
    int have = gfx_window_monitor_size(&mw, &mh);
    int cur_ok = sscanf(cfg_value("FZFR_WINDOW_SIZE"), "%dx%d", &cw, &ch) == 2;
    bool listed = false;
    for (size_t i = 0; i < sizeof kSizes / sizeof *kSizes; i++) {
        int w = kSizes[i][0], h = kSizes[i][1];
        bool cur = cur_ok && w == cw && h == ch;
        if (have && (w > mw || h > mh) && !cur && !(w == 1920 && h == 1080)) continue;
        listed |= cur;
        sz[n][0] = w, sz[n][1] = h, n++;
    }
    if (cur_ok && !listed) {   // the current size where its area puts it
        int at = n;
        while (at > 0 && (long)sz[at - 1][0] * sz[at - 1][1] > (long)cw * ch) at--;
        memmove(sz[at + 1], sz[at], sizeof sz[0] * (n - at));
        sz[at][0] = cw, sz[at][1] = ch, n++;
    }
    char vals[MAX_SIZES][24], shown[MAX_SIZES][32];
    const char *pv[MAX_SIZES], *pn[MAX_SIZES];
    for (int i = 0; i < n; i++) {
        snprintf(vals[i], sizeof vals[i], "%dx%d", sz[i][0], sz[i][1]);
        snprintf(shown[i], sizeof shown[i], "%d × %d", sz[i][0], sz[i][1]);   // U+00D7, the multiplication sign
        pv[i] = vals[i];
        pn[i] = shown[i];
    }
    opt_choice_list("FZFR_WINDOW_SIZE", UI_MENU_WINDOW_SIZE, pv, pn, n, UI_MENU_WINDOW_SIZE_DESC);
}

static void row_gpu(void) {
    const char *vals[MAX_GPUS + 1], *names[MAX_GPUS + 1];
    char idx[MAX_GPUS][4];
    vals[0] = "";
    names[0] = menu_text(UI_MENU_GPU_AUTO);
    for (int i = 0; i < g_gpu_n; i++) {
        snprintf(idx[i], sizeof idx[i], "%d", i);
        vals[i + 1] = idx[i];
        names[i + 1] = g_gpu_names[i];
    }
    opt_choice_list("FZFR_GPU_INDEX", UI_MENU_GPU, vals, names, g_gpu_n + 1, UI_MENU_GPU_DESC);
}

// The menu's name of a FZFR_VK_PRESENT mode (gfx_window_present_mode); NULL for another.
const char *settings_present_name(const char *mode) {
    static const struct { const char *mode; UiTextId name; } names[] = {
        {"mailbox", UI_MENU_PRESENT_MAILBOX}, {"fifo", UI_MENU_PRESENT_VSYNC}, {"immediate", UI_MENU_PRESENT_IMMEDIATE},
    };
    for (const auto &n : names)
        if (!strcmp(n.mode, mode)) return menu_text(n.name);
    return nullptr;
}

// "in use: VSync" under the Presentation value when the swapchain got another mode than the setting (a driver without
// mailbox gets fifo); NULL when they agree or before the first swapchain.
static const char *present_note(void) {
    const char *got = gfx_window_present_mode(), *name = settings_present_name(got);
    if (!*got || !strcmp(got, cfg_value("FZFR_VK_PRESENT")) || !name) return nullptr;
    static char note[96];
    snprintf(note, sizeof note, menu_text(UI_MENU_PRESENT_IN_USE), name);
    return note;
}

// The HDR row's note under Auto: whether the window is HDR10 now (gfx_hdr.c follows the display live); NULL under Off.
static const char *hdr_note(void) {
    if (!strcmp(cfg_value("FZFR_HDR"), "off")) return nullptr;
    return menu_text(gfx_hdr_active() ? UI_MENU_HDR_ACTIVE : UI_MENU_HDR_INACTIVE);
}

// ---- the tabs

// The card the game runs on: FZFR_GPU_INDEX, else the first dedicated one, as the device pick prefers; 0 without a list
static int gpu_index(void) {
    const char *pick = cfg_get("FZFR_GPU_INDEX");
    int gi = pick && *pick ? atoi(pick) : -1;
    for (int i = 0; gi < 0 && i < g_gpu_n; i++)
        if (g_gpu_discrete[i]) gi = i;
    return gi < 0 || gi >= g_gpu_n ? 0 : gi;
}

// Under an upscaler, frame generation engine or Reflex row: its value applies after a restart (1), or this PC cannot
// run it (2: the game's own picture and pacing stay)
static void engine_note(int state) {
    if (state == 1) opt_text(UI_MENU_AFTER_RESTART, true);
    else if (state == 2) opt_text(UI_MENU_NOT_AVAILABLE, true);
}

// The libraries the upscaler t, the frame generation engine e (fg: on) and RenHDrum picked now need
// (tools/prepare/libs.tsv's features, comma-separated into want). DLSS only for an NVIDIA card (nv), its licence's
// condition. On Linux (windows false) only DLSS and its frame generation: FSR 3.1 has no Linux library, RenHDrum
// publishes no .so, and FSR 4's is the player's own (AMD publishes none). FSR 4 on Windows takes FSR 3.1's files: AMD's
// SDK 2.4.0 library holds both.
static void libs_wanted(char *want, size_t cap, bool nv, const char *t, bool fg, const char *e, bool renhdrum,
                        bool windows) {
    auto add = [&](const char *f) { snprintf(want + strlen(want), cap - strlen(want), "%s%s", *want ? "," : "", f); };
    if (nv && !strcmp(t, "dlss")) add("dlss");
    if (fg && nv && !strcmp(e, "dlss")) add("dlssg");
    if (!windows) return;
    if (!strcmp(t, "fsr3") || !strcmp(t, "fsr4")) add("fsr3");
    if (fg && !strcmp(e, "fsr3")) add("fsr3,fsr3fg");
    if (renhdrum) add("renhdrum");
}

// libs_wanted's, fetched beside the program (on Linux into the game folder) when that pick changes
// (ui/launcher/libs_fetch.cpp): players had to download and copy them by hand.
static void libs_sync(void) {
    bool nv = g_gpu_n <= 0 || g_gpu_nvidia[gpu_index()];   // no list yet: the runtime still says when it cannot run
#ifdef _WIN32
    const bool windows = true;
#else
    const bool windows = false;
#endif
    char want[64] = "";
    libs_wanted(want, sizeof want, nv, cfg_value("FZFR_TEMPORAL"), strcmp(cfg_value("FZFR_FRAMEGEN"), "off") != 0,
                cfg_value("FZFR_FG_ENGINE"), !strcmp(cfg_value("FZFR_RENHDRUM"), "1"), windows);
    static char last[64];
    if (!strcmp(want, last)) return;
    snprintf(last, sizeof last, "%s", want);
    if (*want) libs_fetch_start(want);
}

// engine_note, or what the download of feature (name: the engine's) is doing: its progress, its failure, or that the
// files it brought load at the next start (an engine that found none at start says "not available" until then)
static void libs_note(const char *feature, const char *name, int state) {
    LibsState s = libs_state();
    char text[512];
    bool mine = state != 0 && strstr(s.features, feature);
    if (mine && s.running) {
        int pct = s.total > 0 ? (int)(s.done * 100 / s.total) : 0;
        snprintf(text, sizeof text, menu_text(UI_MENU_LIB_FETCHING), name, pct);
        opt_text(text);
    } else if (mine && s.finished < 0) {
        snprintf(text, sizeof text, menu_text(UI_MENU_LIB_FAILED), name, s.error);
        opt_text(text, true);
    } else if (mine && s.fetched > 0) {
        snprintf(text, sizeof text, menu_text(UI_MENU_LIB_READY), name);
        opt_text(text, true);
    } else engine_note(state);
}

// The note under the upscaler row for the engine t picked: its library's download, or what vk_tmp_menu_state says
// (state, engine_note). FSR 4 on Windows shows the download of FSR 3.1's files under its own name. no_library: Linux's
// FSR 4 without its library, which AMD does not publish: where one goes, read at the next start.
static void temporal_note(const char *t, const char *const names[4], int state, bool no_library) {
    bool fsr4 = !strcmp(t, "fsr4"), dlss = !strcmp(t, "dlss");
    if (fsr4 && no_library) {
        opt_text(UI_MENU_FSR4_LINUX_LIBRARY, true);
        return;
    }
    libs_note(dlss ? "dlss" : "fsr3", names[dlss ? 1 : fsr4 ? 3 : 2], state);
}

// DLSS, FSR 3.1 or FSR 4 in the place of the game's upscale (gfx/vk/exec/vk_temporal.c), live
#ifndef _WIN32
// Whether fsr4's library is nowhere it is looked for (Linux), looked up again only when a setting changes: the row
// asked on every frame of the open menu, one or two access() calls each (review of #1173). Picking fsr4 or setting
// FZFR_FSR4_LIBRARY moves cfg_version; a file put in place with the menu open shows at the next change of any row.
static bool fsr4_library_missing(void) {
    static unsigned seen;
    static bool looked, missing;
    unsigned v = cfg_version();
    if (!looked || v != seen) {
        char path[4096];
        missing = !vk_tmp_fsr4_library_path(path, sizeof path);
        looked = true, seen = v;
    }
    return missing;
}
#endif

static void row_temporal(void) {
    // the engines this PC can have: DLSS with an NVIDIA card, FSR 4 with AMD's library, and the one picked
    static const char *const all[] = {"off", "fsr3", "fsr4", "dlss"};
    const char *all_names[4] = {menu_text(UI_MENU_PERF_OFF), "AMD FSR 3.1", "AMD FSR 4", "NVIDIA DLSS"};
    const char *now = cfg_value("FZFR_TEMPORAL"), *vals[4], *names[4];
    bool has[4] = {true, true, true, g_gpu_n > 0 && g_gpu_nvidia[gpu_index()]};
#ifndef _WIN32
    has[2] = !fsr4_library_missing();
#endif
    int n = 0;
    for (int i = 0; i < 4; i++)
        if (has[i] || !strcmp(now, all[i])) vals[n] = all[i], names[n++] = all_names[i];
    opt_choice_list("FZFR_TEMPORAL", UI_MENU_TEMPORAL, vals, names, n, UI_MENU_TEMPORAL_DESC);
    libs_sync();
    const char *t = cfg_value("FZFR_TEMPORAL");
    const char *engine[4] = {all_names[0], all_names[3], all_names[1], all_names[2]};   // temporal_note's order
    bool no_library = false;   // Windows: FSR 4 is in AMD's own library, fetched with FSR 3.1's files
#ifndef _WIN32
    no_library = !strcmp(t, "fsr4") && fsr4_library_missing();
#endif
    temporal_note(t, engine, vk_tmp_menu_state("FZFR_TEMPORAL"), no_library);
}

// The quality row's 100 % entry for the upscaler t picked, by the name its maker gives the mode: NVIDIA's DLAA; AMD's
// "Native AA" for FSR 3.1 and FSR 4 (FSR's quality modes, AMD's documentation). No engine picked: the text it had.
static UiTextId native_quality_label(const char *t) {
    return !strcmp(t, "fsr3") || !strcmp(t, "fsr4") ? UI_MENU_TQ_NATIVE_AA : UI_MENU_TQ_NATIVE;
}

// The render resolution's names with their size in pixels: "Quality (2560 x 1440)"
static void row_render_resolution(void) {
    static const char *const vals[] = {"native", "quality", "balanced", "performance", "ultra"};
    const UiTextId ids[5] = {native_quality_label(cfg_value("FZFR_TEMPORAL")), UI_MENU_TQ_QUALITY, UI_MENU_TQ_BALANCED,
                             UI_MENU_TQ_PERFORMANCE, UI_MENU_TQ_ULTRA};
    static char text[5][96];
    const char *names[5];
    for (int i = 0; i < 5; i++) {
        int w, h;
        if (game_video_render_size(vals[i], &w, &h)) snprintf(text[i], sizeof text[i], "%s (%d x %d)", menu_text(ids[i]), w, h);
        else snprintf(text[i], sizeof text[i], "%s", menu_text(ids[i]));
        names[i] = text[i];
    }
    opt_choice_list("FZFR_TEMPORAL_QUALITY", UI_MENU_TEMPORAL_QUALITY, vals, names, 5, UI_MENU_TEMPORAL_QUALITY_DESC);
}

// Every row here but Shadow resolution is live: the game's own Graphics option opens this page (core/boot/game_video.c)
static void tab_graphics(float scale) {
    opt_begin("##graphics", scale);
    opt_group(UI_MENU_TAB_SCREEN);
    opt_toggle("FZFR_FULLSCREEN", UI_MENU_FULLSCREEN, UI_MENU_FULLSCREEN_DESC);
    if (strcmp(cfg_value("FZFR_FULLSCREEN"), "1")) row_window_size();
    static const UiTextId present[] = {UI_MENU_PRESENT_MAILBOX, UI_MENU_PRESENT_VSYNC, UI_MENU_PRESENT_IMMEDIATE};
    opt_choice("FZFR_VK_PRESENT", UI_MENU_PRESENT, present, 3, UI_MENU_PRESENT_DESC, present_note());
    static const UiTextId fit[] = {UI_MENU_PICTURE_FIT_KEEP, UI_MENU_PICTURE_FIT_STRETCH};
    opt_choice("FZFR_PICTURE_FIT", UI_MENU_PICTURE_FIT, fit, 2, UI_MENU_PICTURE_FIT_DESC);
    static const UiTextId hdr[] = {UI_MENU_FPS_AUTO, UI_MENU_PERF_OFF};   // FZFR_HDR auto|off, live (gfx_present.c)
    opt_choice("FZFR_HDR", UI_MENU_HDR, hdr, 2, UI_MENU_HDR_DESC, hdr_note());
    row_gpu();
    opt_group(UI_MENU_GROUP_RESOLUTION);
    {
        static const char *const vals[] = {"auto", "720", "900", "1080", "1440", "2160"};
        static char sizes[sizeof(vals) / sizeof(vals[0])][24];   // as wide as the aspect ratio makes them
        const char *names[sizeof(vals) / sizeof(vals[0])] = {menu_text(UI_MENU_FPS_AUTO)};
        for (size_t i = 1; i < sizeof(vals) / sizeof(vals[0]); i++) {
            int lines = atoi(vals[i]);
            snprintf(sizes[i], sizeof sizes[i], lines == 2160 ? "%d x %d (4K)" : "%d x %d", game_video_columns(lines), lines);
            names[i] = sizes[i];
        }
        opt_choice_list("FZFR_RESOLUTION", UI_MENU_RESOLUTION, vals, names, sizeof(vals) / sizeof(vals[0]), UI_MENU_RESOLUTION_DESC);
        if (vk_vram_full()) opt_text(UI_MENU_VRAM_FULL, true);
    }
    {
        static const char *const vals[] = {"16:9", "window", "21:9", "32:9"};
        const char *names[] = {"16:9", menu_text(UI_MENU_ASPECT_WINDOW), "21:9", "32:9"};
        opt_choice_list("FZFR_ASPECT", UI_MENU_ASPECT, vals, names, 4, UI_MENU_ASPECT_DESC);
    }
    row_temporal();
    row_render_resolution();
    {
        static const char *const pv[] = {"default", "j", "k", "l", "m"};
        // Default names the model it stands for, so K under DLAA reads as NVIDIA's choice beside L and M (#2): the one
        // NVIDIA's SDK gives the quality mode, as vk_temporal.c's run_upscaler reports it (Performance M, Ultra
        // Performance L, the others K)
        const char *tq = cfg_value("FZFR_TEMPORAL_QUALITY");
        char dflt[64];
        snprintf(dflt, sizeof dflt, "%s (%c)", menu_text(UI_MENU_DLSS_PRESET_DEFAULT),
                 !strcmp(tq, "performance") ? 'M' : !strcmp(tq, "ultra") ? 'L' : 'K');
        const char *pn[5] = {dflt, "J", "K", "L", "M"};
        if (!strcmp(cfg_value("FZFR_TEMPORAL"), "dlss"))
            opt_choice_list("FZFR_DLSS_PRESET", UI_MENU_DLSS_PRESET, pv, pn, 5, UI_MENU_DLSS_PRESET_DESC);
        static const char *const cv[] = {"off", "on"};   // CAS on the upscaler's picture (vk_temporal.c), live
        const char *cn[2] = {menu_text(UI_MENU_PERF_OFF), menu_text(UI_MENU_ON)};
        opt_choice_list("FZFR_CAS", UI_MENU_CAS, cv, cn, 2, UI_MENU_CAS_DESC);
        if (!strcmp(cfg_value("FZFR_CAS"), "on"))
            opt_slider("FZFR_CAS_SHARPNESS", UI_MENU_CAS_SHARPNESS, 0, 100, UI_MENU_CAS_SHARPNESS_DESC, 5, "%.0f %%");
    }
    static const UiTextId up[] = {UI_MENU_UPSCALER_FSR, UI_MENU_UPSCALER_BILINEAR};
    opt_choice("FZFR_UPSCALER", UI_MENU_UPSCALER, up, 2, UI_MENU_UPSCALER_DESC);
    if (!strcmp(cfg_value("FZFR_UPSCALER"), "fsr"))
        opt_slider("FZFR_SHARPNESS", UI_MENU_SHARPNESS, 0, 100, UI_MENU_SHARPNESS_DESC, 5, "%.0f %%");
    opt_group(UI_MENU_QUALITY);
    static const UiTextId quality[] = {UI_MENU_DETAIL_LOW, UI_MENU_DETAIL_MEDIUM, UI_MENU_DETAIL_HIGH, UI_MENU_DETAIL_ULTRA};
    opt_choice("FZFR_QUALITY", UI_MENU_QUALITY, quality, 4, UI_MENU_QUALITY_DESC);
    {   // a floor on anisotropic filtering (gfx/vk/tex/vk_tex_slots.c make_sampler)
        static const char *const vals[] = {"game", "2", "4", "8", "16"};
        const char *names[5] = {menu_text(UI_MENU_ANISO_GAME), "2x", "4x", "8x", "16x"};
        opt_choice_list("FZFR_ANISO", UI_MENU_ANISO, vals, names, 5, UI_MENU_ANISO_DESC);
    }
    // the game's post effects, live (core/boot/patches.c, #2)
    opt_toggle("FZFR_FOG", UI_MENU_FOG, UI_MENU_FOG_DESC);
    opt_toggle("FZFR_MOTION_BLUR", UI_MENU_MOTION_BLUR, UI_MENU_MOTION_BLUR_DESC);
    opt_toggle("FZFR_VIGNETTE", UI_MENU_VIGNETTE, UI_MENU_VIGNETTE_DESC);
    opt_toggle("FZFR_CHROMATIC_ABERRATION", UI_MENU_CHROMATIC, UI_MENU_CHROMATIC_DESC);
    {   // the share of the console's scenery distances, from the next race (core/boot/patches.c draw_distance, #10)
        static const char *const vals[] = {"30", "50", "75", "100"};
        const char *names[4] = {"30 %", "50 %", "75 %", menu_text(UI_MENU_DRAW_DISTANCE_CONSOLE)};
        opt_choice_list("FZFR_DRAW_DISTANCE", UI_MENU_DRAW_DISTANCE, vals, names, 4, UI_MENU_DRAW_DISTANCE_DESC);
    }
    {   // from the next start (core/boot/game_video.c kShadowHalf, #12)
        static const char *const vals[] = {"half", "console", "double"};
        const char *names[3] = {menu_text(UI_MENU_SHADOW_SIZE_HALF), menu_text(UI_MENU_SHADOW_SIZE_CONSOLE),
                                menu_text(UI_MENU_SHADOW_SIZE_DOUBLE)};
        opt_choice_list("FZFR_SHADOW_SIZE", UI_MENU_SHADOW_SIZE, vals, names, 3, UI_MENU_SHADOW_SIZE_DESC);
    }
    opt_group(UI_MENU_GROUP_PERFORMANCE);
    {
        static const char *const vals[] = {"30", "60", "120"};
        opt_choice_list("FZFR_FPS", UI_MENU_FPS, vals, vals, 3, UI_MENU_FPS_DESC);
    }
    {   // frames made between the game's (gfx/vk/device/vk_framegen.c), live
        static const char *const vals[] = {"off", "auto", "2", "3", "4", "120"};
        const char *names[6] = {menu_text(UI_MENU_PERF_OFF), menu_text(UI_MENU_FPS_AUTO), "2x", "3x", "4x", "120 fps"};
        opt_choice_list("FZFR_FRAMEGEN", UI_MENU_FRAMEGEN, vals, names, 6, UI_MENU_FRAMEGEN_DESC);
        if (vk_fg_uneven()) opt_text(UI_MENU_FRAMEGEN_UNEVEN, true);   // a fixed factor that judders on this screen
    }
    static const UiTextId perf[] = {UI_MENU_PERF_OFF, UI_MENU_PERF_FPS, UI_MENU_PERF_FULL};
    opt_choice("FZFR_PERF_OVERLAY", UI_MENU_PERF_OVERLAY, perf, 3, UI_MENU_PERF_OVERLAY_DESC);
    opt_end();
}

static void tab_sound(float scale) {
    opt_begin("##sound", scale);
    opt_slider("FZFR_VOLUME", UI_MENU_VOLUME, 0, 100, UI_MENU_VOLUME_DESC, 5, "%.0f %%");
    opt_toggle("FZFR_BACKGROUND_MUTE", UI_MENU_BACKGROUND_MUTE, UI_MENU_BACKGROUND_MUTE_DESC);   // audio/audio_mixer.c
    opt_toggle("FZFR_MUTE", UI_MENU_MUTE, UI_MENU_MUTE_DESC);   // also the Mute Toggle key (Controls tab, menu_mute_key)
    opt_end();
}

// Each player's controller and its battery (input/input_power.c), over the settings (discussion #516). On the start
// screen the gamepads start on first use and follow hotplug through input_hotplug (the main page keeps its own list).
static void pad_rows(void) {
    if (!input_gamepads_running()) return;
    opt_group(UI_MENU_PADS);
    int shown = 0;
    for (int p = 0; p < INPUT_MAX_PLAYERS; p++) {
        InputPower w;
        if (input_pad_power(p, &w) == INPUT_POWER_NONE) continue;
        char id[16], label[128], value[64];
        snprintf(id, sizeof id, "##pad%d", p + 1);
        snprintf(label, sizeof label, menu_text(UI_MENU_PAD_PLAYER), p + 1, w.name);
        input_power_text(&w, value, sizeof value);
        // A controller with a player before it trades places with that player's, so any order takes a few presses.
        // Not on the start screen: Play runs the game as another process, which gives them out again.
        if (!input_pad_can_move_up(p)) opt_info(id, label, value, UI_MENU_PAD_BATTERY_DESC);
        else if (opt_button_text(id, label, UI_MENU_PAD_MOVE_DESC, value) && input_pad_swap(p, p - 1))
            input_rumble(p - 1, 0x8000, 0x8000, 250);   // which one moved, among equal ones
        shown++;
    }
    if (!shown) opt_text(UI_MENU_PADS_NONE);
}

// Under the Menu shortcut description while Guide is picked: Steam's overlay opens on it too (as does the
// Xbox Game Bar on Windows), so the game may never see it.
static const char *shortcut_guide_note(void) {
    if (strcmp(cfg_value("FZFR_MENU_SHORTCUT"), "guide")) return nullptr;
    return menu_text(UI_MENU_SHORTCUT_STEAM_NOTE);
}

static void tab_controls(float scale) {
    opt_begin("##controls", scale);
    pad_rows();
    static const UiTextId shortcut[] = {UI_MENU_SHORTCUT_STICKS, UI_MENU_SHORTCUT_MINUS_PLUS, UI_MENU_SHORTCUT_GUIDE};
    opt_choice("FZFR_MENU_SHORTCUT", UI_MENU_MENU_SHORTCUT, shortcut, 3, UI_MENU_MENU_SHORTCUT_DESC, nullptr,
               shortcut_guide_note());
    opt_toggle("FZFR_MENU_TOUCHPAD", UI_MENU_MENU_TOUCHPAD, UI_MENU_MENU_TOUCHPAD_DESC);   // input.c, live
    opt_slider("FZFR_STICK_DEADZONE", UI_MENU_STICK_DEADZONE, 0, 40, UI_MENU_STICK_DEADZONE_DESC, 1, "%.0f %%");   // input.c
    binds_rows(scale);
    opt_end();
    binds_after_page();
}

// ---- the bug report helpers and the reset of every setting
static bool g_modal;   // the reset confirmation is open: B and Esc close it, not the menu; L / R stay on the page

// Every setting the menu shows back to its default (the environment's keys stay), written to fzfr.ini.
static void reset_all(void) {
    const char *keys[128];
    int n = 0;
    for (int i = 0; n < 128 && cfg_meta_at(i); i++) keys[n++] = cfg_meta_at(i)->key;
    int done = cfg_reset(keys, n);
    opt_save_soon();
    rt_log("menu: reset %d settings to their defaults", done);
}

// A button's result shown in its value for a few seconds: 1 done (done_text), -1 failed.
struct ActionNote { uint64_t until; int result; };

static const char *action_value(const ActionNote &a, UiTextId done_text) {
    if (!a.result || plat_now_ns() > a.until) return "";
    return menu_text(a.result > 0 ? done_text : UI_MENU_ACTION_FAILED);
}

static void action_done(ActionNote &a, bool ok) { a = {plat_now_ns() + 3000000000ull, ok ? 1 : -1}; }

// The menu's language, the log folder, the system's details for a report, and the reset
static void tab_general(float scale) {
    static ActionNote copy_note, log_note;
    opt_begin("##general", scale);
    // the order of cfg.c's MENU_LANG values, after Automatic
    static const UiTextId langs[] = {
        UI_MENU_MENU_LANG_AUTO, UI_MENU_LANGNAME_EN, UI_MENU_LANGNAME_JA, UI_MENU_LANGNAME_FR,
        UI_MENU_LANGNAME_DE, UI_MENU_LANGNAME_IT, UI_MENU_LANGNAME_ES, UI_MENU_LANGNAME_NL,
        UI_MENU_LANGNAME_PT, UI_MENU_LANGNAME_PT_BR, UI_MENU_LANGNAME_RU, UI_MENU_LANGNAME_ZH_HANS,
        UI_MENU_LANGNAME_ZH_HANT, UI_MENU_LANGNAME_KO, UI_MENU_LANGNAME_ES_419, UI_MENU_LANGNAME_CA,
        UI_MENU_LANGNAME_GL, UI_MENU_LANGNAME_EU, UI_MENU_LANGNAME_PL, UI_MENU_LANGNAME_TR, UI_MENU_LANGNAME_UK,
        UI_MENU_LANGNAME_TH, UI_MENU_LANGNAME_VI, UI_MENU_LANGNAME_ID, UI_MENU_LANGNAME_AR, UI_MENU_LANGNAME_HI,
    };
    opt_choice("FZFR_MENU_LANG", UI_MENU_MENU_LANG, langs, sizeof langs / sizeof *langs, UI_MENU_MENU_LANG_DESC);
    if (opt_button("##open_log", UI_MENU_OPEN_LOG, UI_MENU_OPEN_LOG_DESC, action_value(log_note, UI_MENU_OPEN_LOG))) {
        char dir[PLAT_PATH_MAX * 3];
        bool ok = sysinfo_log_folder(dir, sizeof dir) && plat_open_folder(dir);
        if (!ok) action_done(log_note, false);   // success shows as the opened folder
    }
    if (opt_button("##copy_info", UI_MENU_COPY_INFO, UI_MENU_COPY_INFO_DESC,
                   action_value(copy_note, UI_MENU_COPY_INFO_DONE))) {
        static char text[16384];
        action_done(copy_note, sysinfo_text(text, sizeof text) > 0 && plat_clipboard_set(text));
    }
    bool ask = opt_button("##reset", UI_MENU_RESET, UI_MENU_RESET_DESC);
    opt_end();
    if (ask) ImGui::OpenPopup("##reset_confirm");   // at the level BeginPopupModal looks it up

    // the confirmation, over the menu; Cancel has the cursor first
    g_modal = false;
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    if (ImGui::BeginPopupModal("##reset_confirm", nullptr,
                               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize)) {
        g_modal = true;
        ImGui::TextUnformatted(menu_text(UI_MENU_RESET_CONFIRM));
        ImGui::Spacing();
        const char *yes = menu_text(UI_MENU_RESET_YES), *no = menu_text(UI_MENU_RESET_NO);
        const ImGuiStyle &st = ImGui::GetStyle();
        float bw = fmaxf(ImGui::CalcTextSize(yes).x, ImGui::CalcTextSize(no).x) + st.FramePadding.x * 4;
        bool close = false;
        if (ImGui::Button(no, ImVec2(bw, 0))) close = true;
        if (ImGui::IsWindowAppearing()) ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button(yes, ImVec2(bw, 0))) {
            reset_all();
            close = true;
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false))
            close = true;
        if (close) {
            ImGui::CloseCurrentPopup();
            opt_focus_key("##reset");   // back on the row it came from
        }
        ImGui::EndPopup();
    }
}

static const UiTextId kTabNames[TAB_COUNT] = {UI_MENU_TAB_GRAPHICS, UI_MENU_TAB_SOUND, UI_MENU_TAB_CONTROLS,
                                              UI_MENU_TAB_GENERAL};
static int g_tab = TAB_GRAPHICS;               // the tab shown
static int g_tab_request = -1;  // select this tab at the next layout; -1 none
static int g_focus_page = -1;   // this tab's first row takes the cursor once it is shown; -1 none

void settings_select(int tab) { g_tab_request = tab; }

void settings_opened(void) {
    g_focus_page = g_tab_request >= 0 ? g_tab_request : g_tab;   // the first row has the cursor
    g_modal = false;
}

// The in-game menu opened (discussion #577): no row takes the cursor, layout_menu focuses "Continue" instead, so a
// stray D-pad deflection on open cannot retune a setting. A pending tab request survives: tab switches in
// settings_tabs still focus the new page's first row, and the test hook's settings_select(0) keeps its screenshots
// on the first row.
void settings_opened_menu(void) {
    g_focus_page = -1;
    g_modal = false;
}

bool settings_modal(void) { return g_modal || binds_modal(); }

// The tabs in their order. Returns how many.
static int tab_order(int *out) {
    int n = 0;
    for (int k = TAB_GRAPHICS; k <= TAB_GENERAL; k++) out[n++] = k;
    return n;
}

void settings_tabs(float scale, float bottom) {
    int order[TAB_COUNT + 16], ntabs = tab_order(order);
    int step = settings_modal()                                                                          ? 0
             : ImGui::IsKeyPressed(ImGuiKey_GamepadR1, false) || ImGui::IsKeyPressed(ImGuiKey_E, false) ? 1
             : ImGui::IsKeyPressed(ImGuiKey_GamepadL1, false) || ImGui::IsKeyPressed(ImGuiKey_Q, false) ? -1
                                                                                                         : 0;
    if (step) {
        int at = 0;
        for (int i = 0; i < ntabs; i++)
            if (order[i] == g_tab) at = i;
        g_tab_request = order[(at + step + ntabs) % ntabs];
    }
    if (g_tab_request >= 0) g_focus_page = g_tab_request;   // the new page's first row takes the cursor

    if (ImGui::BeginTabBar("##tabs", ImGuiTabBarFlags_NoTabListScrollingButtons)) {
        for (int at = 0; at < ntabs; at++) {
            int k = order[at];
            char label[128];
            snprintf(label, sizeof label, "  %s  ###tab%d", menu_text(kTabNames[k]), k);   // the id stays per language
            bool open = ImGui::BeginTabItem(label, nullptr, g_tab_request == k ? ImGuiTabItemFlags_SetSelected : 0);
            if (!open) continue;
            g_tab = k;
            if (g_focus_page == k) {
                opt_focus_first();
                g_focus_page = -1;
            }
            ImGui::Spacing();
            // the page's rows are a NavFlattened child of this window itself: ImGui clips the items of a direct child
            // only, so behind a second child level the rows scrolled out above the tabs won D-pad moves from the
            // buttons and the tabs (up from "Continue" went to the tabs, down from the tabs to "Continue")
            opt_reserve_bottom(bottom);
            switch (k) {
            case TAB_GRAPHICS: tab_graphics(scale); break;
            case TAB_SOUND: tab_sound(scale); break;
            case TAB_CONTROLS: tab_controls(scale); break;
            case TAB_GENERAL: tab_general(scale); break;
            }
            ImGui::EndTabItem();
        }
        g_tab_request = -1;
        ImGui::EndTabBar();
    }
}

void settings_tabs_done(void) {
    if (g_tab != TAB_GENERAL) g_modal = false;
}
