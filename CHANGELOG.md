# Changelog

## 1.0.3

- Fixed slow motion when rendering falls below the selected 30 or 60 FPS. The game can now run up to four physics and gameplay updates per rendered frame to keep the race at normal speed.
- Improved the spacing of generated frames when rendering falls behind. At 24 rendered FPS, 2× frame generation can send about 48 frames per second to the display.

### Testing and limits

In Linux race tests on a Radeon RX 9070 XT with rendering capped at 24 and 25 FPS, the race timer kept pace with the wall clock at both settings. At 24 FPS with 2× generation we measured about 48 Vulkan presents per second. These were simulated slowdowns on a desktop. Steam Deck performance remains unverified.

- The CPU still needs to run 60 updates per second. Below 15 rendered FPS, or during long stalls, the game can still slow down.
- Generated frames can show artifacts around the HUD and moving objects. A fixed 60 Hz display can show uneven motion at 48 FPS.
- Set `FZFR_FRAME_SKIP=0` at launch to restore the original update behavior if you encounter a regression.
- The rare AMD GPU hang reported in 1.0.2 remains unresolved.

## 1.0.2

- Fixed missing trees and grass, and large stray shapes across the track, seen on NVIDIA cards. The copy of game memory kept in video memory could miss what the GPU itself wrote while a track loaded, and kept the old bytes from then on. Reproduced and fixed on an RTX 3060. The shader change in 1.0.1 was not the cause.

## 1.0.1

- Fixed a crash after a race, when the results screen asked for the player's profile picture.
- Fixed a crash that could happen at startup, when the graphics device was set up. Windows was the most likely to show it.
- The Windows version now starts under Proton and Wine instead of closing while it loads.
- Possible fix for missing trees and large stray shapes reported on an NVIDIA card: shaders that depend on GPU lanes joining again after a branch now ask the driver for it (`VK_KHR_shader_maximal_reconvergence`). This has not been confirmed on NVIDIA yet. `FZFR_VK_MAXIMAL_RECONVERGENCE=0` turns it off.
- Corrected the game version shown in setup and at runtime to FAST Fusion 1.4 (`v262144`). FZFr 1.0.0 already accepted this build.
- Added a debug build for developers, with AI driving and a track unlock tool (`tools/debug/README.md`).

## 1.0.0

The first release statically recompiles FAST Fusion 1.4 for Windows and Linux.

- One download with everything in it: choose your copy of the game, choose a folder, build and play.
- Output up to 4K, 60 fps, full screen, VSync and frame rate limits.
- FSR 3.1 on every card, FSR 4 and DLSS where supported, frame generation and sharpening.
- PC options in the game (F1, Esc or both sticks), opened by its own Graphics page too.
- Keyboard, mouse and controllers, with remapping.
