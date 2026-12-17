// The game's output size, render size, graphics quality and frame rate from the settings (game_video.c)
#pragma once
#include "cpu.h"
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
// out_w x out_h has FZFR_ASPECT's shape
typedef struct { int out_w, out_h, render_w, render_h, mode, fps; } GameVideo;   // mode: 2 low .. 5 ultra
void game_video_file(void *data, uint64_t offset, uint64_t size);   // what the game read of one of its files
int game_video_interval(Cpu *c, int interval, int now);   // nvnWindowSetPresentInterval's (now: the window's): the
                                                          // interval meant, 0 none
void game_video_hosts(uint64_t page);            // the host functions the code patches call, in the patch page
void game_video_present(void);                   // every present: a changed setting reaches the game
int game_video_render_size(const char *quality, int *w, int *h);   // what a FZFR_TEMPORAL_QUALITY draws at now; 0 unknown
int game_video_columns(int lines);               // the output's width for its lines, with FZFR_ASPECT
GameVideo game_video_now(void);                  // all 0 before the game's first set-up
#ifdef __cplusplus
}
#endif
