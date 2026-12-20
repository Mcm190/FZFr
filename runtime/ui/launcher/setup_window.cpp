// The setup window: the player's copy of the game on one line, the folder to build it in on the next, Build. Then the
// build's steps with their progress, and at the end Play. The work itself is tools/prepare/prepare.py in the package's
// own Python (launcher_setup.cpp); nothing of the game is in the package. There is nothing to configure here: the game
// has its own settings menu. The one exception is Linux's FSR 4, an optional third card: AMD publishes no library for
// Linux, so the player points at their own and the setup builds it in. Keyboard and controller reach every button
// (ImGui's navigation).
#include <SDL3/SDL.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <initializer_list>
#include <vulkan/vulkan.h>

#include "imgui.h"
#include "imgui_internal.h"   // RenderTextEllipsis
#include "backends/imgui_impl_sdl3.h"
#include "backends/imgui_impl_sdlrenderer3.h"
#include "ui/launcher/fzf_logo.h"
#include "ui/launcher/launcher.h"
#include "ui/launcher/launcher_browse.h"
#include "ui/launcher/launcher_finddumps.h"
#include "ui/launcher/launcher_look.h"
#include "ui/launcher/launcher_renderer.h"
#include "ui/launcher/launcher_setup.h"
#include "ui/menu/menu_look.h"
#include "vk_gpu_check.h"

extern "C" {
#include "cfg.h"
#include "platform/platform.h"
#include "ui_text.h"
void rt_log(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
extern const char rt_port_version[];
void app_icon_set(SDL_Window *w);   // build/obj/rt/app_icon.c, drawn by tools/build/icon.py
}

#ifdef _WIN32
#define EXE "FZFr.exe"
#define SEP "\\"
#else
#define EXE "FZFr"
#define SEP "/"
#endif

static struct {
    SDL_Window *win;
    SDL_Renderer *ren;
    ImGuiStyle base;
    float scale;
    ImFont *title, *head;
    char exe_dir[1024];
    char source[1024], folder[1024];
    char fsr4[1024];        // Linux: the folder of the player's FSR 4 library, built into the game; empty: none
    char fsr4_note[1200];   // why the folder last picked for it was not taken
    bool fsr4_kept;         // folder holds an FSR 4 library from before, which a build without one keeps
    bool built_before;      // folder holds an earlier build: only what changed is done again
    Uint32 picked;          // a dialog's answer, as an event: SDL may give it on another thread
    bool picking, quit, focus_next;
    Uint64 t0, t1;          // when the build started and ended
    char note[1200];        // what Desktop shortcut or Play did
    VkGpuReport gpu;
    // tests: FZFR_SETUP_SHOT=<frame>[:build|:done], FZFR_SETUP_SHOT_OUT=<file>
    long shot_at;
    const char *shot_state;
} W;

static ImVec4 col(ImU32 c) { return ImGui::ColorConvertU32ToFloat4(c); }
static ImU32 lerp(ImU32 a, ImU32 b, float t) {
    ImVec4 x = col(a), y = col(b);
    return ImGui::ColorConvertFloat4ToU32(
        ImVec4(x.x + (y.x - x.x) * t, x.y + (y.y - x.y) * t, x.z + (y.z - x.z) * t, x.w + (y.w - x.w) * t));
}

enum { PICK_SOURCE, PICK_FOLDER, PICK_FSR4 };   // what a dialog's answer is for (picked)
static const char FSR4_LIB[] = "amd_fidelityfx_upscaler_vk.so";   // the name the game looks for (vk_tmp_ffx.cpp)

// ---- paths
static void exe_dir(char *out, size_t cap) {
    if (!plat_exe_path(out, cap)) {
        snprintf(out, cap, ".");
        return;
    }
    if (char *s = plat_last_sep(out)) *s = 0;
}

static void join(char *out, size_t cap, const char *dir, const char *name) {
    size_t n = strlen(dir);
    snprintf(out, cap, "%s%s%s", dir, n && (dir[n - 1] == '/' || dir[n - 1] == '\\') ? "" : SEP, name);
}

static SDL_EnumerationResult SDLCALL any_entry(void *any, const char *, const char *) {
    *(bool *)any = true;
    return SDL_ENUM_SUCCESS;
}

static bool in_folder(const char *name) {
    char path[1200];
    join(path, sizeof path, W.folder, name);
    return SDL_GetPathInfo(path, nullptr);
}

// The folder to build in. One with a finished game in it has its own copy of the player's exefs/ and romfs/: an update
// is built from those, so the player does not look for the copy again (another can still be picked).
static void use_folder(const char *folder) {
    snprintf(W.folder, sizeof W.folder, "%s", folder);
    W.built_before = in_folder("setup-state.json");
    W.fsr4_kept = in_folder(FSR4_LIB);
    if (!W.source[0] && W.built_before && (in_folder(EXE) || in_folder("setup-ready")) && in_folder("exefs" SEP "main") &&
        in_folder("romfs"))
        snprintf(W.source, sizeof W.source, "%s", W.folder);
}

// A folder the player picked: itself when it is empty or holds an earlier build, else FZFr inside it, so a click on
// Downloads does not fill Downloads with the game's files.
static void set_folder(const char *picked) {
    char path[1200];
    join(path, sizeof path, picked, "setup-state.json");
    bool used = false;
    if (!SDL_GetPathInfo(path, nullptr)) SDL_EnumerateDirectory(picked, any_entry, &used);
    if (used) join(path, sizeof path, picked, "FZFr");
    use_folder(used ? path : picked);
}

// The folder picked for FSR 4: taken when the library is in it (prepare.py checks it is one), else said why not.
static void set_fsr4(const char *picked) {
    char lib[1200];
    join(lib, sizeof lib, picked, FSR4_LIB);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(lib, &info) && info.type == SDL_PATHTYPE_FILE) {
        snprintf(W.fsr4, sizeof W.fsr4, "%s", picked);
        W.fsr4_note[0] = 0;
    } else {
        snprintf(W.fsr4_note, sizeof W.fsr4_note, menu_text(UI_SETUP_FSR4_MISSING), picked);
    }
}

static void SDLCALL picked(void *which, const char *const *files, int) {
    SDL_Event e = {};
    e.type = W.picked;
    e.user.code = (int)(intptr_t)which;   // PICK_*
    e.user.data1 = files && files[0] ? SDL_strdup(files[0]) : nullptr;
    if (!SDL_PushEvent(&e)) SDL_free(e.user.data1);
}

// ---- the window
static bool open_window(void) {
    const char *bg = getenv("FZFR_BACKGROUND_WINDOW");   // tests: no focus
    bool background = bg && *bg && strcmp(bg, "0");
    SDL_SetHint(SDL_HINT_APP_ID, "fzfr");
    if (background) SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    if (!SDL_Init(SDL_INIT_VIDEO)) return false;
    SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    float ds = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
    if (!(ds > 0)) ds = 1;
    int w = (int)(1280 * ds), h = (int)(720 * ds);
    SDL_Rect use;
    if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &use) && use.w > 0 && use.h > 0) {
        float fit = SDL_min(0.9f * use.w / w, 0.9f * use.h / h);
        if (fit < 1) w = (int)(w * fit), h = (int)(h * fit);
    }
    W.win = SDL_CreateWindow("FZFr Setup", w, h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN |
                                                     (background ? SDL_WINDOW_NOT_FOCUSABLE : 0));
    if (!W.win) return false;
    app_icon_set(W.win);
    W.ren = launcher_create_renderer(W.win);
    if (!W.ren) return false;
    SDL_SetRenderVSync(W.ren, 1);
    SDL_SetWindowMinimumSize(W.win, SDL_min((int)(960 * ds), w), SDL_min((int)(540 * ds), h));
    return true;
}

static void restyle(float scale) {
    if (scale == W.scale && !menu_look_fonts_stale()) return;
    ImGui::GetStyle() = W.base;
    ImGui::GetStyle().ScaleAllSizes(scale);
    menu_look_fonts(scale);
    W.title = menu_look_font_at(44.0f * scale);
    W.head = menu_look_font_at(32.0f * scale);
    ImGui_ImplSDLRenderer3_DestroyFontsTexture();
    ImGui_ImplSDLRenderer3_CreateFontsTexture();
    W.scale = scale;
}

// Whether a graphics card here can run the game (vk_gpu_check.h), asked once: better told before a long build.
static void check_gpu(void) {
    VkApplicationInfo ai = {VK_STRUCTURE_TYPE_APPLICATION_INFO};
    ai.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci = {VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ci.pApplicationInfo = &ai;
    VkInstance inst;
    W.gpu.best = -1;
    if (vkCreateInstance(&ci, nullptr, &inst) != VK_SUCCESS) return;
    vk_gpu_report(inst, &W.gpu);
    vkDestroyInstance(inst, nullptr);
}

static bool gpu_bad(void) {
    return W.gpu.best < 0 || W.gpu.gpu[W.gpu.best].type == VK_PHYSICAL_DEVICE_TYPE_CPU;
}

// ---- drawing
static const ImU32 BLUE = IM_COL32(58, 134, 255, 255), CYAN = IM_COL32(64, 214, 255, 255),
                   ORANGE = IM_COL32(255, 138, 51, 255), NIGHT = IM_COL32(9, 12, 26, 255),
                   PANEL = IM_COL32(15, 19, 37, 255);

// The mark (fzf_logo.h), height h with its top left at p; off: a copy moved back, for its trail.
static void logo(ImDrawList *dl, ImVec2 p, float h, float off, ImU32 a, ImU32 b) {
    ImDrawListFlags flags = dl->Flags;
    if (off > 0) dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;   // see-through: soft edges would show every seam
    for (const FzfQuad &q : kFzf) {
        ImVec2 v[4];
        for (int i = 0; i < 4; i++)
            v[i] = ImVec2(p.x - off + h * (q.letter * FZF_ADVANCE + q.x[i] + FZF_SLANT * (1 - q.y[i])), p.y + h * q.y[i]);
        ImU32 c = lerp(a, b, q.letter * 0.5f);
        dl->AddConvexPolyFilled(v, 4, c);
        if (!(off > 0)) dl->AddPolyline(v, 4, c, ImDrawFlags_Closed, 1.0f);   // no seam between two bars
    }
    dl->Flags = flags;
}

// The left side: night sky, streaks of light going by, the mark and what this is.
static void art(ImDrawList *dl, float w, float h) {
    float s = W.scale, t = W.shot_at ? 3.0f : (float)ImGui::GetTime();
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, h), NIGHT, IM_COL32(16, 22, 58, 255), IM_COL32(44, 24, 70, 255),
                                IM_COL32(12, 14, 34, 255));
    dl->PushClipRect(ImVec2(0, 0), ImVec2(w, h), true);
    for (int i = 0; i < 46; i++) {
        float r1 = fmodf(sinf(i * 12.9898f) * 43758.5453f, 1.0f), r2 = fmodf(sinf(i * 78.233f) * 12543.123f, 1.0f);
        r1 = fabsf(r1), r2 = fabsf(r2);
        float len = (90 + 260 * r2) * s, speed = (160 + 620 * r1) * s, span = w + len * 2;
        float x = fmodf(r2 * span + t * speed, span) - len, y = h * (i + 0.5f) / 46, lean = len * 0.16f;
        ImU32 c = i % 5 == 0 ? ORANGE : i % 3 == 0 ? CYAN : BLUE;
        int alpha = (int)(26 + 110 * r1);
        ImU32 head = (c & ~IM_COL32_A_MASK) | ((ImU32)alpha << IM_COL32_A_SHIFT), tail = c & ~IM_COL32_A_MASK;
        float th = (1.0f + 2.2f * r1) * s;
        ImVec2 a(x, y + lean * 0.5f), b(x + len, y - lean * 0.5f);
        dl->PrimReserve(6, 4);
        ImDrawIdx idx = (ImDrawIdx)dl->_VtxCurrentIdx;
        ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
        for (int k : {0, 1, 2, 0, 2, 3}) dl->PrimWriteIdx((ImDrawIdx)(idx + k));
        dl->PrimWriteVtx(a, uv, tail), dl->PrimWriteVtx(b, uv, head);
        dl->PrimWriteVtx(ImVec2(b.x, b.y + th), uv, head), dl->PrimWriteVtx(ImVec2(a.x, a.y + th), uv, tail);
    }
    float lh = fminf(h * 0.22f, (w - 110 * s) / FZF_WIDTH), lw = lh * FZF_WIDTH;
    ImVec2 p((w - lw) * 0.5f, h * 0.34f);
    for (int k = 6; k > 0; k--) {
        int a = 12 + (6 - k) * 5;
        logo(dl, p, lh, k * 9 * s, IM_COL32(58, 134, 255, a), IM_COL32(255, 138, 51, a));
    }
    logo(dl, p, lh, 0, IM_COL32(255, 255, 255, 255), IM_COL32(255, 255, 255, 255));
    float y = p.y + lh + 26 * s;
    auto centred = [&](ImFont *f, ImU32 c, const char *text) {
        float fs = f->FontSize;
        ImVec2 sz = f->CalcTextSizeA(fs, FLT_MAX, 0, text);
        dl->AddText(f, fs, ImVec2((w - sz.x) * 0.5f, y), c, text);
        y += sz.y + 8 * s;
    };
    centred(W.head, IM_COL32(255, 255, 255, 240), "FZFr");
    centred(ImGui::GetFont(), LOOK_HEADING, menu_text(UI_LAUNCH_SUBTITLE));
    char ver[64];
    snprintf(ver, sizeof ver, "%s", rt_port_version);
    dl->AddText(ImVec2(28 * s, h - 28 * s - ImGui::GetTextLineHeight()), LOOK_DIM, ver);
    dl->PopClipRect();
}

static bool accent(const char *label, ImVec2 size) {
    ImGui::PushStyleColor(ImGuiCol_Button, col(IM_COL32(38, 104, 235, 255)));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, col(BLUE));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, col(IM_COL32(28, 84, 200, 255)));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1, 1, 1, 1));
    ImGui::PushFont(W.head);
    bool hit = ImGui::Button(label, size);
    ImGui::PopFont();
    ImGui::PopStyleColor(4);
    return hit;
}

static void wrapped(ImU32 c, const char *text) {
    ImGui::PushTextWrapPos(0);
    ImGui::PushStyleColor(ImGuiCol_Text, c);
    ImGui::TextUnformatted(text);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
}

// A step's mark: a disc with a tick once done, a ring with an arc going round while it runs, an empty ring before.
static void mark(ImDrawList *dl, ImVec2 c, float r, bool done, bool now) {
    float s = W.scale;
    if (done) {
        dl->AddCircleFilled(c, r, LOOK_OK, 28);
        ImVec2 tick[3] = {ImVec2(c.x - r * 0.46f, c.y + r * 0.04f), ImVec2(c.x - r * 0.10f, c.y + r * 0.38f),
                          ImVec2(c.x + r * 0.48f, c.y - r * 0.32f)};
        dl->AddPolyline(tick, 3, PANEL, 0, 2.4f * s);
        return;
    }
    dl->AddCircle(c, r - s, LOOK_LINE, 28, 2.2f * s);
    if (!now) return;
    float a = W.shot_at ? 0.6f : (float)ImGui::GetTime() * 5.0f;
    dl->PathArcTo(c, r - s, a, a + 1.9f, 16);
    dl->PathStroke(CYAN, 0, 2.6f * s);
}

// One choice as a card: its number (a tick once made), its title, the path chosen and its button. true: pressed.
static bool choice(int n, UiTextId title, const char *path, const char *empty, UiTextId button) {
    float s = W.scale, w = ImGui::GetContentRegionAvail().x, lh = ImGui::GetTextLineHeight(), pad = 20 * s;
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + pad * 2 + lh * 2 + 8 * s);
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, IM_COL32(255, 255, 255, 12), 10 * s);
    dl->AddRect(a, b, path[0] ? IM_COL32(91, 201, 138, 90) : LOOK_LINE, 10 * s, 0, 1.5f * s);
    float r = lh * 0.62f, cx = a.x + pad + r, cy = (a.y + b.y) * 0.5f;
    if (path[0]) {
        mark(dl, ImVec2(cx, cy), r, true, false);
    } else {
        char d[4];
        snprintf(d, sizeof d, "%d", n);
        ImVec2 ds = ImGui::CalcTextSize(d);
        dl->AddCircle(ImVec2(cx, cy), r, BLUE, 28, 2 * s);
        dl->AddText(ImVec2(cx - ds.x * 0.5f, cy - ds.y * 0.5f), LOOK_TEXT, d);
    }
    const char *bt = menu_text(button);
    float bw = fmaxf(ImGui::CalcTextSize(bt).x + 36 * s, 170 * s), bh = lh + 22 * s, tx = cx + r + 18 * s;
    float tr = b.x - pad - bw - 16 * s;
    dl->AddText(ImVec2(tx, a.y + pad), LOOK_TEXT, menu_text(title));
    const char *line = path[0] ? path : empty;
    ImGui::PushStyleColor(ImGuiCol_Text, path[0] ? LOOK_HEADING : LOOK_DIM);
    ImGui::RenderTextEllipsis(dl, ImVec2(tx, a.y + pad + lh + 8 * s), ImVec2(tr, b.y), tr, tr, line, nullptr, nullptr);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(b.x - pad - bw, cy - bh * 0.5f));
    ImGui::PushID(n);
    bool hit = ImGui::Button(bt, ImVec2(bw, bh));
    ImGui::PopID();
    ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + 14 * s));
    ImGui::Dummy(ImVec2(0, 0));
    if (path[0] && ImGui::IsMouseHoveringRect(a, ImVec2(tr, b.y))) ImGui::SetTooltip("%s", path);
    return hit;
}

static void failure(const SetupState &st, char *out, size_t cap) {
    static const struct { const char *code; UiTextId text; } kWhy[] = {
        {"source", UI_SETUP_ERR_SOURCE},       {"nogame", UI_SETUP_ERR_NOGAME},       {"encrypted", UI_SETUP_ERR_ENCRYPTED},
        {"version", UI_SETUP_ERR_VERSION},     {"romfs", UI_SETUP_ERR_ROMFS},         {"failed", UI_SETUP_ERR_FAILED},
        {"io", UI_SETUP_ERR_IO},               {"stopped", UI_SETUP_ERR_STOPPED},     {"cancelled", UI_SETUP_ERR_CANCELLED},
        {"no_setup", UI_SETUP_ERR_NO_SETUP},   {"moved", UI_SETUP_ERR_MOVED},         {"mismatch", UI_SETUP_ERR_MISMATCH},
        {"space", UI_SETUP_ERR_SPACE},         {"fsr4", UI_SETUP_ERR_FSR4}};
    char why[600];
    snprintf(why, sizeof why, "%s", st.error);
    for (const auto &w : kWhy)
        if (!strcmp(st.code, w.code)) snprintf(why, sizeof why, menu_text(w.text), st.error);
    snprintf(out, cap, menu_text(UI_LAUNCH_SETUP_FAILED), why);
}

static void start(void) {
    W.t0 = SDL_GetTicks(), W.t1 = 0;
    W.note[0] = 0;
    SDL_CreateDirectory(W.folder);
    setup_start(W.exe_dir, W.folder, W.source, W.fsr4);
}

// ---- the pages of the right side
static void page_choose(const SetupState &st) {
    float s = W.scale;
    ImGui::PushFont(W.title);
    ImGui::TextUnformatted(menu_text(UI_SETUP_HEADING));
    ImGui::PopFont();
    wrapped(LOOK_HEADING, menu_text(UI_SETUP_INTRO));
    ImGui::Dummy(ImVec2(0, 8 * s));
    if (st.finished < 0) {
        char why[700];
        failure(st, why, sizeof why);
        wrapped(LOOK_BAD, why);
    }
    if (gpu_bad()) {
#ifdef _WIN32
        const char *help = menu_text(UI_LAUNCH_GPU_HELP_WIN);
#else
        const char *help = menu_text(UI_LAUNCH_GPU_HELP);
#endif
        wrapped(LOOK_WARN, menu_text(UI_LAUNCH_GPU_NONE));
        wrapped(LOOK_DIM, help);
    }
    ImGui::BeginDisabled(W.picking);
    FoundDump found[FOUND_MAX];
    int looking = 0, n = finddumps_list(found, FOUND_MAX, &looking);
    if (!W.source[0])   // the first copy found of the version the setup takes
        for (int i = 0; i < n; i++)
            if (strcmp(found[i].version, "?")) {
                snprintf(W.source, sizeof W.source, "%s", found[i].path);
                break;
            }
    if (choice(1, UI_LAUNCH_SOURCE, W.source, menu_text(looking ? UI_LAUNCH_FOUND_SEARCHING : UI_LAUNCH_NO_SOURCE),
               UI_SETUP_CHOOSE_GAME)) {
        W.picking = true;
        browse_dialog(W.win, BROWSE_FILE, menu_text(UI_SETUP_CHOOSE_GAME), nullptr, "Switch 2 package (.nup)", "nup;nx",
                      picked, (void *)(intptr_t)PICK_SOURCE);
    }
    if (choice(2, UI_SETUP_FOLDER, W.folder, "", UI_LAUNCH_PICK)) {
        W.picking = true;
        char at[1024];   // the dialog opens on the nearest folder that is there
        snprintf(at, sizeof at, "%s", W.folder);
        while (!SDL_GetPathInfo(at, nullptr)) {
            char *sep = plat_last_sep(at);
            if (!sep || sep == at) break;
            *sep = 0;
        }
        browse_dialog(W.win, BROWSE_FOLDER, menu_text(UI_SETUP_FOLDER), at, nullptr, nullptr, picked,
                      (void *)(intptr_t)PICK_FOLDER);
    }
#ifndef _WIN32
    if (choice(3, UI_SETUP_FSR4, W.fsr4, menu_text(W.fsr4_kept ? UI_SETUP_FSR4_KEPT : UI_SETUP_FSR4_NONE),
               UI_LAUNCH_PICK)) {
        W.picking = true;
        browse_dialog(W.win, BROWSE_FOLDER, menu_text(UI_SETUP_FSR4), W.fsr4[0] ? W.fsr4 : nullptr, nullptr, nullptr,
                      picked, (void *)(intptr_t)PICK_FSR4);
    }
    if (W.fsr4_note[0]) wrapped(LOOK_WARN, W.fsr4_note);
    if (W.fsr4[0]) {
        if (ImGui::Button(menu_text(UI_SETUP_FSR4_CLEAR))) W.fsr4[0] = 0;
        ImGui::SameLine();
    }
#endif
    if (ImGui::Button(menu_text(UI_SETUP_LOOSE))) {   // exefs/ and romfs/ folders instead of one file
        W.picking = true;
        browse_dialog(W.win, BROWSE_FOLDER, menu_text(UI_SETUP_LOOSE), nullptr, nullptr, nullptr, picked,
                      (void *)(intptr_t)PICK_SOURCE);
    }
    ImGui::Dummy(ImVec2(0, 4 * s));
    if (!setup_available(W.exe_dir)) wrapped(LOOK_BAD, menu_text(UI_LAUNCH_NO_TOOLS));
    ImGui::BeginDisabled(!W.source[0] || !W.folder[0]);
    if (W.focus_next && W.source[0]) ImGui::SetKeyboardFocusHere(), W.focus_next = false;
    if (accent(menu_text(W.built_before ? UI_SETUP_UPDATE : UI_SETUP_BUILD),
               ImVec2(ImGui::GetContentRegionAvail().x, 68 * s)))
        start();
    ImGui::EndDisabled();
    ImGui::EndDisabled();
    wrapped(LOOK_DIM, menu_text(UI_SETUP_TIME));
}

static const UiTextId kStep[SETUP_STEPS] = {UI_LAUNCH_STEP_CHECK,   UI_LAUNCH_STEP_EXEFS,   UI_LAUNCH_STEP_ROMFS,
                                            UI_LAUNCH_STEP_GENERATE, UI_LAUNCH_STEP_COMPILE, UI_LAUNCH_STEP_SHADERS,
                                            UI_LAUNCH_STEP_WARM,    UI_LAUNCH_STEP_INSTALL};

static void page_build(const SetupState &st) {
    float s = W.scale, lh = ImGui::GetTextLineHeight(), row = lh + 20 * s, r = lh * 0.5f;
    ImGui::PushFont(W.title);
    ImGui::TextUnformatted(menu_text(UI_SETUP_BUILDING));
    ImGui::PopFont();
    Uint64 sec = (SDL_GetTicks() - W.t0) / 1000;
    char line[1200];
    snprintf(line, sizeof line, "%d:%02d  ·  %s", (int)(sec / 60), (int)(sec % 60), W.folder);
    wrapped(LOOK_HEADING, line);
    ImGui::Dummy(ImVec2(0, 14 * s));
    ImDrawList *dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < SETUP_STEPS; i++) {
        bool now = st.step == i;
        ImVec2 p = ImGui::GetCursorScreenPos();
        float avail = ImGui::GetContentRegionAvail().x, cy = p.y + row * 0.5f, ty = cy - lh * 0.5f;
        ImGui::Dummy(ImVec2(avail, row - ImGui::GetStyle().ItemSpacing.y));
        mark(dl, ImVec2(p.x + r, cy), r, st.done[i] != 0, now);
        const char *name = menu_text(kStep[i]);
        float x = p.x + r * 2 + 16 * s;
        dl->AddText(ImVec2(x, ty), st.done[i] || now ? LOOK_TEXT : LOOK_DIM, name);
        if (!now || st.done[i]) continue;
        x = fmaxf(x + ImGui::CalcTextSize(name).x + 20 * s, p.x + avail * 0.5f);
        char count[48] = "";
        if (st.total > 0) snprintf(count, sizeof count, "%d %%", (int)(100 * st.progress / st.total));
        float cw = ImGui::CalcTextSize("100 %").x + 14 * s, right = p.x + avail;
        ImVec2 a(x, cy - 5 * s), b(right - cw, cy + 5 * s);
        if (b.x - a.x < 40 * s) continue;
        dl->AddRectFilled(a, b, LOOK_RAISED, 5 * s);
        float span = b.x - a.x;
        if (st.total > 0) {
            float f = fminf(1.0f, fmaxf(0.0f, (float)st.progress / (float)st.total));
            dl->AddRectFilled(a, ImVec2(a.x + fmaxf(10 * s, span * f), b.y), BLUE, 5 * s);
            dl->AddText(ImVec2(right - ImGui::CalcTextSize(count).x, ty), LOOK_HEADING, count);
        } else {
            float band = span * 0.28f, x0 = a.x + (span + band) * (float)fmod(ImGui::GetTime() * 0.7, 1.0) - band;
            dl->AddRectFilled(ImVec2(fmaxf(a.x, x0), a.y), ImVec2(fminf(b.x, x0 + band), b.y), BLUE, 5 * s);
        }
    }
    ImGui::Dummy(ImVec2(0, 16 * s));
    if (ImGui::Button(menu_text(UI_LAUNCH_CANCEL), ImVec2(180 * s, lh + 24 * s))) setup_cancel();
}

// The game just built, in a process of its own; this window's environment (the AppImage's library path, its folder for
// the setup's own log) is not the game's.
static void play(const char *exe) {
    SDL_Environment *env = SDL_CreateEnvironment(true);
    for (const char *k : {"LD_LIBRARY_PATH", "FZFR_GAME_DIR", "APPDIR", "APPIMAGE", "ARGV0", "OWD"})
        SDL_UnsetEnvironmentVariable(env, k);
    const char *args[] = {exe, nullptr};
    SDL_PropertiesID p = SDL_CreateProperties();
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)args);
    SDL_SetPointerProperty(p, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetStringProperty(p, SDL_PROP_PROCESS_CREATE_WORKING_DIRECTORY_STRING, W.folder);
    SDL_Process *proc = SDL_CreateProcessWithProperties(p);
    if (proc) SDL_DestroyProcess(proc), W.quit = true;
    else snprintf(W.note, sizeof W.note, "%s", SDL_GetError());
    SDL_DestroyProperties(p);
    SDL_DestroyEnvironment(env);
}

// Where the game is, as a card that cannot be missed: the program's name large and its folder in full below, wrapped
// instead of cut. A click opens the folder.
static void where_card(const char *exe) {
    float s = W.scale, pad = 20 * s, lh = ImGui::GetTextLineHeight(), w = ImGui::GetContentRegionAvail().x;
    float icon = 64 * s, tx = pad + icon + 18 * s, tw = w - tx - pad;
    ImVec2 ps = ImGui::CalcTextSize(W.folder, nullptr, false, tw);
    ImGui::PushFont(W.head);
    float nh = ImGui::GetTextLineHeight();
    ImGui::PopFont();
    float h = fmaxf(icon, lh + nh + ps.y + 12 * s) + pad * 2;
    ImVec2 a = ImGui::GetCursorScreenPos(), b(a.x + w, a.y + h);
    bool hit = ImGui::InvisibleButton("where", ImVec2(w, h)), over = ImGui::IsItemHovered() || ImGui::IsItemFocused();
    ImDrawList *dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(a, b, over ? IM_COL32(91, 201, 138, 44) : IM_COL32(91, 201, 138, 26), 10 * s);
    dl->AddRect(a, b, LOOK_OK, 10 * s, 0, 2 * s);
    // a folder, drawn
    ImVec2 f(a.x + pad, (a.y + b.y) * 0.5f - icon * 0.36f);
    dl->AddRectFilled(f, ImVec2(f.x + icon * 0.45f, f.y + icon * 0.3f), LOOK_OK, 5 * s);
    dl->AddRectFilled(ImVec2(f.x, f.y + icon * 0.12f), ImVec2(f.x + icon, f.y + icon * 0.74f), LOOK_OK, 6 * s);
    float y = a.y + (h - (lh + nh + ps.y + 12 * s)) * 0.5f;
    dl->AddText(ImVec2(a.x + tx, y), LOOK_HEADING, menu_text(UI_SETUP_WHERE));
    y += lh + 6 * s;
    ImGui::PushFont(W.head);
    dl->AddText(ImVec2(a.x + tx, y), LOOK_TEXT, EXE);
    ImGui::PopFont();
    y += nh + 6 * s;
    dl->AddText(ImGui::GetFont(), ImGui::GetFontSize(), ImVec2(a.x + tx, y), LOOK_TEXT, W.folder, nullptr, tw);
    if (over) ImGui::SetTooltip("%s", exe);
    if (hit) plat_open_folder(W.folder);
}

static void page_done(void) {
    float s = W.scale, lh = ImGui::GetTextLineHeight();
    char exe[1200], line[64];
    join(exe, sizeof exe, W.folder, EXE);
    ImGui::PushFont(W.title);
    ImGui::TextUnformatted(menu_text(UI_SETUP_READY));
    ImGui::PopFont();
    if (!W.t1) W.t1 = SDL_GetTicks();
    Uint64 sec = (W.t1 - W.t0) / 1000;
    snprintf(line, sizeof line, "%d:%02d", (int)(sec / 60), (int)(sec % 60));
    wrapped(LOOK_HEADING, line);
    ImGui::Dummy(ImVec2(0, 4 * s));
    where_card(exe);
    wrapped(LOOK_DIM, menu_text(UI_SETUP_READY_HELP));
    ImGui::Dummy(ImVec2(0, 18 * s));
    if (W.focus_next) ImGui::SetKeyboardFocusHere(), W.focus_next = false;
    if (accent(menu_text(UI_LAUNCH_PLAY), ImVec2(ImGui::GetContentRegionAvail().x, 76 * s))) play(exe);
    float bw = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button(menu_text(UI_LAUNCH_OPEN_FOLDER), ImVec2(bw, lh + 26 * s))) plat_open_folder(W.folder);
    ImGui::SameLine();
    if (ImGui::Button(menu_text(UI_LAUNCH_SHORTCUT), ImVec2(bw, lh + 26 * s))) {
        char made[1100] = "";
        int ok = plat_desktop_shortcut("FZFr", exe, W.folder, made, sizeof made);
        snprintf(W.note, sizeof W.note, menu_text(ok ? UI_LAUNCH_SHORTCUT_DONE : UI_LAUNCH_SHORTCUT_FAILED), made);
    }
    if (W.note[0]) wrapped(LOOK_HEADING, W.note);
}

static void frame(float w, float h, const SetupState &st) {
    float s = W.scale, left = floorf(w * 0.40f);
    ImDrawList *bg = ImGui::GetBackgroundDrawList();
    bg->AddRectFilled(ImVec2(0, 0), ImVec2(w, h), PANEL);
    art(bg, left, h);
    ImGui::SetNextWindowPos(ImVec2(left, 0));
    ImGui::SetNextWindowSize(ImVec2(w - left, h));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(48 * s, 44 * s));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0);
    ImGui::Begin("##setup", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                         ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
    ImGui::PopStyleVar(2);
    if (st.running) page_build(st);
    else if (st.finished > 0) page_done();
    else page_choose(st);
    const char *legal = menu_text(UI_LAUNCH_NO_GAME_DATA);
    ImVec2 sz = ImGui::CalcTextSize(legal);
    bg->AddText(ImVec2(w - 48 * s - sz.x, h - 28 * s - sz.y), LOOK_DIM, legal);
    ImGui::End();
}

static void save_shot(void) {
    const char *out = getenv("FZFR_SETUP_SHOT_OUT");
    SDL_Surface *p = SDL_RenderReadPixels(W.ren, nullptr);
    if (p) SDL_SavePNG(p, out && *out ? out : "setup.png"), SDL_DestroySurface(p);
}

int setup_window_wanted(void) {
    char dir[1024], setup[1100];
    exe_dir(dir, sizeof dir);
    join(setup, sizeof setup, dir, "setup");
    return plat_dir_exists(setup);
}

int setup_window_run(void) {
    exe_dir(W.exe_dir, sizeof W.exe_dir);
    if (const char *e = getenv("FZFR_SETUP_SHOT")) {
        W.shot_at = atol(e);
        W.shot_state = strchr(e, ':') ? strchr(e, ':') + 1 : "";
    }
    if (!open_window()) {
        rt_log("setup: no window: %s", SDL_GetError());
        char msg[400];
        snprintf(msg, sizeof msg, "The setup's window cannot open: %.300s", SDL_GetError());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "FZFr", msg, nullptr);
        return 70;
    }
    W.picked = SDL_RegisterEvents(1);
    W.focus_next = true;
    ImGui::CreateContext();
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = io.LogFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    launcher_look_style(W.base);
    W.base.FrameRounding = 8;
    ImGui_ImplSDL3_InitForSDLRenderer(W.win, W.ren);
    ImGui_ImplSDLRenderer3_Init(W.ren);
    check_gpu();
    const char *home = SDL_GetUserFolder(SDL_FOLDER_HOME), *launcher = getenv("RECOMPLAUNCHER_DATA");
    if (launcher && *launcher) {   // started by RecompLauncher without its own setup: the folder it keeps for the game
        use_folder(launcher);
    } else if (home && *home) {
        char games[1024];
        join(games, sizeof games, home, "Games" SEP "FZFr");
        set_folder(games);
    }
    // tests: the choices and the build without a click
    if (const char *e = getenv("FZFR_SETUP_SOURCE")) snprintf(W.source, sizeof W.source, "%s", e);
    if (const char *e = getenv("FZFR_SETUP_FOLDER")) set_folder(e);
    if (const char *e = getenv("FZFR_SETUP_FSR4")) set_fsr4(e);
    if (!W.shot_at || getenv("FZFR_SETUP_FIND")) finddumps_start(W.exe_dir, "");
    if (getenv("FZFR_SETUP_GO")) start();
    bool was_running = false, shown = false;
    for (long n = 1; !W.quit; n++) {
        SetupState st = setup_state();
        if (W.shot_state && !strcmp(W.shot_state, "build")) {   // the page as it looks half way, for a picture
            st.running = 1, st.step = 4, st.progress = 62, st.total = 100;
            for (int i = 0; i < SETUP_STEPS; i++) st.done[i] = i < 4;
        } else if (W.shot_state && !strcmp(W.shot_state, "done")) st.finished = 1;
        if (was_running && !st.running) {
            W.focus_next = true;
            if (st.finished > 0) W.t1 = SDL_GetTicks();
            if (getenv("FZFR_SETUP_GO")) W.quit = true;
        }
        was_running = st.running;
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == W.picked) {
                W.picking = false;
                if (const char *path = (const char *)e.user.data1) {
                    if (e.user.code == PICK_FOLDER) set_folder(path);
                    else if (e.user.code == PICK_FSR4) set_fsr4(path);
                    else snprintf(W.source, sizeof W.source, "%s", path);
                }
                SDL_free(e.user.data1);
                continue;
            }
            if (e.type == SDL_EVENT_QUIT) W.quit = true;
            if (e.type == SDL_EVENT_KEY_DOWN && e.key.scancode == SDL_SCANCODE_F11 && !e.key.repeat)
                SDL_SetWindowFullscreen(W.win, !(SDL_GetWindowFlags(W.win) & SDL_WINDOW_FULLSCREEN));
            SDL_ConvertEventToRenderCoordinates(W.ren, &e);   // ImGui is laid out in pixels
            ImGui_ImplSDL3_ProcessEvent(&e);
        }
        int pw, ph;
        SDL_GetCurrentRenderOutputSize(W.ren, &pw, &ph);
        restyle(menu_look_scale((uint32_t)ph));
        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        io.DisplaySize = ImVec2((float)pw, (float)ph);
        io.DisplayFramebufferScale = ImVec2(1, 1);
        ImGui::NewFrame();
        if (browse_active()) browse_draw((float)pw, (float)ph, W.scale);
        else frame((float)pw, (float)ph, st);
        ImGui::Render();
        SDL_SetRenderDrawColor(W.ren, 0, 0, 0, 255);
        SDL_RenderClear(W.ren);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), W.ren);
        if (W.shot_at && n == W.shot_at) save_shot(), W.quit = true;
        if (!shown) SDL_ShowWindow(W.win), shown = true;
        SDL_RenderPresent(W.ren);
    }
    if (setup_state().running) setup_cancel();
    int failed = setup_state().finished < 0;
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(W.ren);
    SDL_DestroyWindow(W.win);
    SDL_Quit();
    return getenv("FZFR_SETUP_GO") && failed ? 1 : 0;
}
