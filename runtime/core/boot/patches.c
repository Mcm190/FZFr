// Code patch sets (recomp/patches.py, gen.py --patches). The generator lifts both the original and the replacement
// instructions of every patched site, and rt_patch_on[set] picks one when the site runs, so a set is switched at start
// without touching code, and also while the game runs (rt_patch_switch). The sets, their environment switches and
// defaults, and the patch page come from the game code's tables (gamelib.h, from the generated patches.h); without them
// (C generated without --patches) there are no sets and every site runs the original.
//
// The patch page is the first 4 KiB page after main's image, inside the module window memory.c reserved: replacement
// code reaches it with one branch. A call to an address in it is a call of the host function registered there
// (game_video.c). Probe modes never call rt_patches_init: every set stays off.
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cfg.h"
#include "game_video.h"
#include "gamelib.h"
#include "host.h"
#include "platform/platform.h"

// Sets that take away what a Graphics row shows (patches-fastfusion.txt, #2): the row's off is the set's on. They follow
// the row at start and while the game runs (rt_patches_follow_cfg), and their own switch (FZFR_NO_*) is not read.
static const struct { const char *set, *key; } kShown[] = {
    {"novignette", "FZFR_VIGNETTE"}, {"nochromatic", "FZFR_CHROMATIC_ABERRATION"}, {"nomotionblur", "FZFR_MOTION_BLUR"}};

static const char *shown_key(const char *set) {
    for (size_t k = 0; k < sizeof kShown / sizeof *kShown; k++)
        if (!strcmp(set, kShown[k].set)) return kShown[k].key;
    return NULL;
}

// The Draw distance row's factor, which the drawdistance set's sites multiply ComInstance's static LOD distance multiply
// by (patches-fastfusion.txt, #10): a float in the patch page. An instance reads it as it sets its LOD up, so a change
// reaches the scenery of the next race
#define DRAW_DISTANCE 0x800

static void draw_distance(const RtGame *g) {
    float f = (float)cfg_int_in("FZFR_DRAW_DISTANCE", 30, 100) / 100;
    uint32_t bits;
    memcpy(&bits, &f, sizeof bits);
    __atomic_store_n((uint32_t *)(uintptr_t)(g->patch_page + DRAW_DISTANCE), bits, __ATOMIC_RELAXED);
}

void rt_patches_init(void) {
    const RtGame *g = rt_game();
    if (!g->npatch_sets) return;
    if (!plat_mem_commit(g->patch_page, 0x1000))
        rt_fatal("patches: cannot commit the patch page at %#llx", (unsigned long long)g->patch_page);
    draw_distance(g);
    char list[512];
    size_t n = 0;
    list[0] = 0;
    for (int i = 0; i < g->npatch_sets; i++) {
        const RtPatchSet *s = &g->patch_sets[i];
        const char *e = cfg_get(s->env), *shown = shown_key(s->name);
        // a set with a row in the settings table takes its default from there; the generated default serves the rest
        if (shown) g->patch_on[i] = (uint8_t)!cfg_bool(shown);
        else g->patch_on[i] = (uint8_t)(cfg_meta(s->env) ? cfg_bool(s->env) : e && *e ? strcmp(e, "0") != 0 : s->on);
        n += (size_t)snprintf(list + n, sizeof list - n, "%s%s %s", i ? ", " : "", s->name, g->patch_on[i] ? "on" : "off");
        if (n >= sizeof list) n = sizeof list - 1;
    }
    rt_log("patches: %s (page %#llx)", list, (unsigned long long)g->patch_page);
}

void rt_patch_hosts(void) {
    const RtGame *g = rt_game();
    if (g->npatch_sets) game_video_hosts(g->patch_page);
}

void rt_patch_switch(int set, int on) {
    const RtGame *g = rt_game();
    if (set >= 0 && set < g->npatch_sets) __atomic_store_n(&g->patch_on[set], (uint8_t)(on != 0), __ATOMIC_RELAXED);
}

// Once a present (game_video_present): the kShown sets switched as their rows are now, and the draw distance's factor,
// when a setting changed.
void rt_patches_follow_cfg(void) {
    static unsigned seen;
    unsigned v = cfg_version();
    if (v == seen) return;
    seen = v;
    const RtGame *g = rt_game();
    if (g->npatch_sets) draw_distance(g);
    for (int i = 0; i < g->npatch_sets; i++) {
        const char *shown = shown_key(g->patch_sets[i].name);
        if (shown) rt_patch_switch(i, !cfg_bool(shown));
    }
}
