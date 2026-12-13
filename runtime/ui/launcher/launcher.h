// The setup window (ui/launcher/setup_window.cpp): the player picks their copy of the game and a folder, and the game is
// built there. Shown by the package with the tools (setup/ beside the program), never by the game it builds.
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

int setup_window_wanted(void);   // the tools are beside this program: it is the setup, not a built game
int setup_window_run(void);      // after cfg_init; the process's exit code

#ifdef __cplusplus
}
#endif
