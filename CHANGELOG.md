# Changelog

## 1.0.19

**Fixes distant shadows that could be missing for a whole race.**

- **The problem.** On some tracks the shadows could stop a short way ahead, with everything behind that line brightly lit.
  It looked like a short shadow distance, but it was a bug in FZFr.
- **The cause.** The game draws moving shadows near the ship all the time. The shadows of the distant track are drawn only
  once, while the race loads. If your PC was briefly slow at that moment, FZFr skipped that picture to keep the game at full
  speed. The distant shadows then stayed missing until the next race loaded.
- **The fix.** FZFr no longer skips the pictures the game draws only once. There is nothing to set, and no added GPU work
  during a race.

| Before | After |
| --- | --- |
| ![Kuiper Outpost with the distant track lit by mistake](https://github.com/Mcm190/FZFr/releases/download/v1.0.19/kuiper-outpost-shadows-before.png) | ![Kuiper Outpost with the distant track in shadow](https://github.com/Mcm190/FZFr/releases/download/v1.0.19/kuiper-outpost-shadows-after.png) |

Reported in [#17](https://github.com/Mcm190/FZFr/issues/17). Thank you!

### Testing and limits

- On Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, leaving that one picture out on purpose gave the same view as the
  report, on Kuiper Outpost. With the fix, a race loaded at only 18 pictures a second had its distant shadows.
- The race timing test now covers this at 60 and 120 updates a second. The old code fails it.
- Only Kuiper Outpost was checked in the game, in Time Attack.
- Not tested with this version: playing on Windows, the Steam Deck, NVIDIA and Intel graphics cards, split screen and
  online races.

## 1.0.18

**Corrects what FZFr tells DLSS about the race's picture, which should fix the blown-out highlights with models L and M.**

- **The problem.** With DLSS model L or M, bright areas clipped more and more over a race. Model K and native rendering
  looked right. *Default* could show it too: it stands for M at *Performance* and L at *Ultra Performance*.
- **The likely cause.** The game upscales its picture before tone mapping, when bright spots are still far above normal
  white, on SDR and HDR displays alike. FZFr told DLSS that this was a finished SDR picture. It also left out the
  automatic exposure that the game asks for on the console.
- **The change.** DLSS now gets the picture as HDR, with automatic exposure. This applies to every DLSS model, so J and K
  may look slightly different too. FSR 3.1 and FSR 4 are unchanged, and there is nothing to set.
- **Sky trails with model L.** These may have the same cause, but that is not certain.

Reported in [#16](https://github.com/Mcm190/FZFr/issues/16). Thank you!

### Testing and limits

- **DLSS itself is not tested.** It needs an NVIDIA RTX card, and the test PC has a Radeon RX 9070 XT. The change follows
  NVIDIA's DLSS programming guide and a captured race frame, whose colours reached 74 where SDR ends at 1. If DLSS looks
  wrong in 1.0.18, please say so in #16 with your model, render resolution and `logs/fzfr.log`.
- On Linux with a Ryzen 7 5800X and that Radeon, a Championship race with FSR 3.1 ran without upscaler errors. Only part
  of one race was run.
- Both the Linux and Windows runtimes compiled cleanly with `--werror`.
- Not tested with this version: playing on Windows, the Steam Deck, NVIDIA and Intel graphics cards, split screen and
  online races.

## 1.0.17

**Adds a live Distance fog toggle, a Double shadow resolution option, and Recomp Achievements integration for RecompLauncher.**

### Fog removal option

- **New: Fog toggle.** Under *Options → Graphics* (and on the game's RecompLauncher page), **Fog** stays **On** by
  default like Motion blur, Vignette and Chromatic aberration. Turn it **Off** to remove distance and volumetric fog
  live during a race without restarting.

| Fog On (default) | Fog Off |
| --- | --- |
| ![Guriin Paaku with distance fog on](https://github.com/Mcm190/FZFr/releases/download/v1.0.17/guriin-paaku-fog-on.png) | ![Guriin Paaku with distance fog off](https://github.com/Mcm190/FZFr/releases/download/v1.0.17/guriin-paaku-fog-off.png) |
| ![Redwood Forest with distance fog on](https://github.com/Mcm190/FZFr/releases/download/v1.0.17/redwood-forest-fog-on.png) | ![Redwood Forest with distance fog off](https://github.com/Mcm190/FZFr/releases/download/v1.0.17/redwood-forest-fog-off.png) |

### Double shadow resolution

- **New: Double choice for Shadow resolution.** **Half** stays the default under *Options → Graphics → Shadow
  resolution* (and in RecompLauncher). Choose **Double** for sharper shadows than **Console**; applies after a restart.
- **Higher memory and GPU cost.** Double renders four times the shadow pixels of Console — up to four `8192 × 8192`
  shadow maps (~528 MiB of shadow maps alone at *Ultra*) — so use it on graphics cards with plenty of video memory.

Both graphics options were requested in [#15](https://github.com/Mcm190/FZFr/issues/15). Thank you!

### Recomp Achievements

- **RecompLauncher integration.** FZFr now integrates the [Recomp Achievements](https://github.com/elripalda/RecompAchievements)
  event SDK and ships a 101-achievement catalog (`tools/build/achievements.json`) built against FAST Fusion 1.4's own
  race results, save data, 45 developer Time Attack benchmarks and 37 Jukebox tracks (the game itself has no built-in
  achievement list).
- **Keeps existing and offline progress.** Local progress is stored in `profile/achievements.json` alongside your saves.
  Existing saves are imported as earlier (Casual) unlocks so players keep credit without treating old records as new
  ranked races; progress earned outside the launcher carries over on the next connected session.
- **Launcher popups.** Once the achievement list in `tools/build/achievements.json` is added to RecompLauncher, the
  launcher handles unlock toasts, syncing and rankings automatically.

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT:

- **Fog toggle:** Verified live on/off toggling at 1080p with FSR 3.1 on Guriin Paaku, Redwood Forest and Vanilla Haze,
  confirming fog stays on by default and clears cleanly when turned off.
- **Double shadow resolution & Vulkan validation:** Verified live on Redwood Forest at *Ultra* with Fog off and FSR 3.1,
  confirming `8192 × 8192` shadow maps and no new Vulkan validation errors beyond the existing baseline.
- **Achievements:** Verified all 101 achievement events, persistence, prior-save import and `fusion_legend` ordering over
  a real `RL_SESSION` socket (`tools/debug/achievements_test.py`), plus live Championship event firing in test mode.
- **Builds:** Both the Linux runtime and cross-compiled Windows runtime built cleanly.
- Not tested inside the live RecompLauncher app (waiting on the catalog being hosted), on a real Windows PC, or on
  NVIDIA and Intel graphics cards.

## 1.0.16

**Fixes a Windows setup error, makes shadows lighter by default, uses less memory on integrated graphics, and adds automatic
setup in RecompLauncher on Linux.**

### Windows setup fixed

- **"Set up failed: the setup stopped" right after pressing Build.** The setup hides a console window when it starts. On some
  PCs, Windows gave that window an ID too large for the way the setup passed it on, and the setup stopped there. All earlier
  versions could do this, and it could come and go.

Reported in [#14](https://github.com/Mcm190/FZFr/issues/14). Thank you!

### Lower GPU use

- **Shadows are back to the size they had up to 1.0.12.** The game draws smaller shadows when the graphics card is
  overloaded. Until 1.0.12 a bug made it think that was always the case. Fixing that in 1.0.13 restored the draw distance,
  but also doubled the width and height of the shadow maps at *Ultra*, which the notes did not say.
- **New: Shadow resolution.** This row under *Options → Graphics* is set to **Half** by default. Choose **Console** for the
  sharper shadows of 1.0.13 to 1.0.15. A change applies after a restart.
- **Check Render resolution too.** It makes a much bigger difference. At a 4K output, *Native* (DLAA) took more than twice
  the GPU time of *Balanced* in our test.

Reported in [#12](https://github.com/Mcm190/FZFr/issues/12). Thank you!

### Less memory on integrated graphics

- An integrated graphics card uses the PC's own memory. When little is left, FZFr now gives back textures the game no
  longer uses. It also reserves memory in smaller blocks. This is aimed at the crash with code 70 and the message "Not
  enough memory for command submission".
- If the PC is still almost out of memory when the game stops, the end of `fzfr.log` now says so.

Reported in [#13](https://github.com/Mcm190/FZFr/issues/13). Thank you!

### RecompLauncher on Linux

- **Easy Setup.** Pick your copy of the game once. RecompLauncher checks it, builds the game and starts it. You no longer
  choose a build folder or change the program it starts.
- **Updates keep everything.** The game, saves and settings stay in `recompdata` inside the launcher's FZFr folder. An
  update builds from the files kept there, so it does not ask for your copy again. RecompLauncher can also back up your saves.
- **Settings in the launcher.** Window mode, resolution, aspect ratio, frame rate, VSync, upscaler, render resolution and
  graphics quality are on the game's page.
- **Simpler updates without the launcher too.** When the setup finds a finished game in the folder you build in, it uses
  the game files already there. This works on Windows and Linux.

### If you already use FZFr with RecompLauncher on Linux

The launcher now uses a new folder, so your old saves do not appear there by themselves. Your old folder is not changed.

1. If you picked FZFr under **Manage → Game Executable**, clear that choice. The old program can otherwise say that the
   game is not in this folder.
2. Run Easy Setup once.
3. Before the first **Play**, copy `profile/` and `fzfr.ini` from your old game folder into `recompdata`.

Thanks to the RecompLauncher player who reported this.

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT.

GPU time per frame at the start line of Cuevas del Sol, 4K output, *Ultra*, FSR 3.1:

| Render resolution | 1.0.12 | Console shadows | Half shadows |
| --- | --- | --- | --- |
| Balanced | 5.79 ms | 6.77 ms | 5.98 ms |
| Native | 12.83 ms | 13.96 ms | 13.15 ms |

With the integrated graphics settings forced on, the same race held 6.9 GB of GPU memory in place of 8.5 GB.

RecompLauncher: we ran the unpacked AppImage with the arguments and variables it uses, for a first build, updates with and
without new game code, wrong copies, and starting the game.

- Not tested on an integrated graphics card, an NVIDIA card or Windows. The crash in #13 was not reproduced here.
- Not tested inside the RecompLauncher app itself, or on the Steam Deck.
- On Windows, RecompLauncher cannot run the setup by itself yet. Use the setup program as before.
- The Windows setup's build ran from start to finish under Wine on Linux, but not on a real Windows PC. The fix for #14 was
  tested there too, with window IDs as large as the ones that failed.

## 1.0.15

**Restores the snow on Mori Icepark and Alpine Trust.**

The ground under the trees and along the track could appear black. FZFr now finds the snow and rock textures
when the game requests a folder with a trailing slash. No graphics settings need to change.

Thanks to [CoryBaxterWh](https://github.com/CoryBaxterWh) for reporting [#11](https://github.com/Mcm190/FZFr/issues/11).

| Before · 1.0.14 | After · 1.0.15 |
| --- | --- |
| ![Mori Icepark with black ground under the trees](https://github.com/Mcm190/FZFr/releases/download/v1.0.15/mori-icepark-before.png) | ![Mori Icepark with snow under the trees](https://github.com/Mcm190/FZFr/releases/download/v1.0.15/mori-icepark-after.png) |
| ![Alpine Trust with black slopes beside the starting grid](https://github.com/Mcm190/FZFr/releases/download/v1.0.15/alpine-trust-before.png) | ![Alpine Trust with snow on the slopes beside the starting grid](https://github.com/Mcm190/FZFr/releases/download/v1.0.15/alpine-trust-after.png) |

### Testing

We checked both tracks through the first lap in Time Attack on Linux with a Radeon RX 9070 XT.
The Windows RTX 5080 configuration from the report remains untested.

## 1.0.14

**Adds a Draw distance setting for weaker graphics cards.**

- **Draw distance.** A new row under *Options → Graphics* lowers the distances at which trees, rocks and other scenery
  are drawn and keep their detail: 75%, 50% or 30% of the console's. The default stays at the console's full distances.
  Lower values mean simpler trees and more pop-in. A change applies from the next race, or when you retry one.

Requested in [#10](https://github.com/Mcm190/FZFr/issues/10). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, in Time Attack on one track at 4K with FSR 4 Quality.
Over the same 40 seconds, GPU work per frame was 8.46 ms at the console's distances, 8.36 ms at 50% and 8.26 ms at 30%,
one run each.

- Expect a small gain: about 2% at 30% in this test. Render resolution and Quality are the first settings to lower.
  The gain on slower graphics cards and on other tracks was not measured.
- The new row is in English in every menu language for now.
- Not tested with this version: playing on Windows, the Steam Deck, NVIDIA and Intel graphics cards, split screen and
  online races.

## 1.0.13

**Restores the console's draw distance for trees, rocks and other scenery.**

- **Less pop-in.** Since 1.0.0 the game believed its GPU was overloaded on every PC and cut the distances at which
  trees, rocks and props change detail and appear to 30% of the console's. Distant scenery popped in close and faded in
  with a visible dither. The game now reads its real GPU load and keeps the console's full distances.

Reported in [#10](https://github.com/Mcm190/FZFr/issues/10). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, in races on Cuevas del Sol full screen at 4K with FSR 4
Quality. The game's GPU load reads 3-6% where it read infinite, and its distance multiplier stays at 1.0 where it fell
to 0.3 within the first lap. The far canyon, its trees and the bridge are now drawn where there was sky. GPU work per
frame rose from about 7.8 to 9.0 ms, still a steady 60 fps.

- More scenery is drawn, so slower graphics cards and the Steam Deck do a little more work per frame than before.
- Not tested with this version: playing on Windows, the Steam Deck, NVIDIA and Intel graphics cards, split screen and
  online races.

## 1.0.12

**Adds switches for motion blur, vignette and chromatic aberration, and lets the Linux setup build FSR 4 in.**

- **Motion blur, Vignette, Chromatic aberration.** New rows under *Options → Graphics* turn off each of the game's own
  post effects. They apply at once, mid-race, and stay on by default to keep the console's look. Each one sets the
  effect's strength to 0 where the game hands it to the shader. The motion vectors that DLSS and FSR use keep working.
- **FSR 4 in the Linux setup.** AMD publishes no FSR 4 library for Linux. The setup window now has an optional
  *AMD FSR 4* card: choose the folder holding your own `amd_fidelityfx_upscaler_vk.so` (a fsr4-vk build, for example).
  The build copies it into the game with its licenses and makes FSR 4 the upscaler. On a card that cannot run FSR 4
  the game still falls back to FSR 3.1. From the command line it is `prepare.py --fsr4 DIR`.
- **DLSS model names its default.** The DLSS row's *Default* now shows the model it stands for, *Default (K)* under DLAA,
  Quality and Balanced. Presets J, K, L and M have been selectable there since 1.0.0, once *AI upscaling* is DLSS.

Requested in [#2](https://github.com/Mcm190/FZFr/issues/2). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT. A full setup with the FSR 4 card built a game that
started with `temporal = fsr4` and ran FSR 4 (4.1.1 FP8) in races. Races were run full screen at 4K with FSR 4 Quality
(2560x1440 -> 3840x2160): all three switches changed the picture live, at a steady 60 fps and ~9.5 ms GPU work either
way. Forcing a large strength at each patched site drew an unmistakable vignette and colour split, which confirms
they are the live ones. Both the Linux and Windows runtimes compiled cleanly with `--werror`.

- Vignette and chromatic aberration are subtle during most races, so their switches change little on many tracks.
- Not tested with this version: playing on Windows, DLSS, the Steam Deck, NVIDIA and Intel graphics cards, split
  screen and online races.

## 1.0.11

**Improves race performance on Windows by pipelining CPU, replay, and GPU work.**

- **The slowdown.** On Windows, even fast machines could miss 120 fps during races while neither the CPU nor the GPU appeared maxed out (for example, ~110 fps with ~2.3 ms guest CPU, ~2.3 ms replay recording, and ~4.5 ms GPU work).
- **The cause.** On Linux, `FZFR_EARLY_READ` defaults to `3`, which automatically turned `FZFR_SUBMIT_CATCHUP` off so the game, replay recording, and GPU overlap across frames. On Windows, `FZFR_EARLY_READ` defaults to `0`, which left `FZFR_SUBMIT_CATCHUP` on: every `nvnQueueSubmitCommands` blocked the render thread until both replay recording and GPU execution finished (~72–76% of each frame spent waiting on a fence), adding guest CPU, replay, and GPU times end-to-end instead of overlapping them.
- **The fix.** `FZFR_SUBMIT_CATCHUP` now defaults to off (`0`) on both Windows and Linux. FAST Fusion already paces pipelining via swapchain acquire waits (`FZFR_ACQUIRE_GPU`), keeps replay within one frame (`FZFR_REPLAY_ASYNC`), and recorded zero early-read waits across Linux race runs. `FZFR_SUBMIT_CATCHUP=1` remains available as an environment override if needed.
- Nothing to set. Linux performance is unchanged (`FZFR_SUBMIT_CATCHUP` was already off there).

Reported in [#5](https://github.com/Mcm190/FZFr/issues/5). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT at 720p uncapped with `FZFR_EARLY_READ=0` (matching Windows defaults): race frames ran at ~123–143 fps (`7.0–8.1 ms` interval, `0.4–2.1 ms` render-thread fence wait, 1-frame replay overlap) compared to ~72–75 fps (`13.3–13.9 ms` interval, `8.0–8.3 ms` fence wait) with `FZFR_SUBMIT_CATCHUP=1` on the same track, with clean visuals across laps 1–2. Both the Linux and Windows runtimes compiled cleanly with `--werror`.

- Not tested directly on a Windows PC or NVIDIA GPU; if you see any visual glitches on Windows with 1.0.11, please attach `fzfr.log` and check whether `FZFR_SUBMIT_CATCHUP=1` changes it.
- Not tested with this version: playing on Windows, DLSS, the Steam Deck, NVIDIA and Intel graphics cards, split screen and online races.

## 1.0.10

**Fixes a random crash during races with FSR 3.1 or DLSS.**

- **The crash.** Partway through a race, the game could close with `FATAL: access violation` on the `vk recorder` thread (reading address `0x130` inside the graphics driver during `vkCmdEndRendering`). It happened only when two threads hit a narrow timing window.
- **The cause.** Since 1.0.5, FZFr prepares a frame's drawing across several processor threads while the main replay thread forwards its own part to the `vk recorder` thread. When a worker thread ran the FSR 3.1 or DLSS upscale on its own command buffer, it suspended a single process-wide recorder flag shared with the replay thread. If that happened right as the replay thread finished its first part, the replay thread could skip waiting for `vk recorder` to drain before closing the command buffer and starting the next one, leaving `vk recorder` to call `vkCmdEndRendering` on an ended or empty command buffer.
- **The fix.** The recorder's active flag is now per thread, so suspending and resuming the recorder only affects the thread that actually owns it and is a no-op on worker threads.
- Nothing to set. Speed and picture are meant to be the same as in 1.0.9.

Reported in [#9](https://github.com/Mcm190/FZFr/issues/9). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, with FSR 3.1 at 1080p. A temporary check on 1.0.9 caught chunk worker threads calling `rec_suspend` over 3,800 times and clearing the replay thread's flag before `rec_end` over 900 times in 25 seconds of racing. With the fix, a full 3-lap championship race ran through results into the next track (over 40,000 FSR 3.1 frames) without error, a separate Vulkan validation run logged no threading or render-pass errors, and the Windows runtime cross-compiled cleanly.

- The crash itself depends on narrow timing and did not happen on this PC before the fix; it has not been verified on the Windows / NVIDIA PC that reported it. If the game still closes during a race, please attach the whole `fzfr.log`.
- Not tested with this version: playing on Windows, DLSS, the Steam Deck, NVIDIA and Intel graphics cards, split screen and online races.

## 1.0.9

**Fixes a crash at the end of a race with DLSS or FSR 3.1.**

- **The crash.** As a race ended, the game could close with `FATAL: access violation` on the `vk chunks` thread. It happened only some of the time.
- **The cause.** On the frame where the race ends, the game upscales its picture twice, once at the race's size and once at the smaller size of the results screen. Since 1.0.5, FZFr prepares a frame's drawing on several processor threads. Those two upscales could then run at the same moment and both rebuild the same image, and one undid the other's work halfway through.
- **The fix.** A frame with more than one upscale is now prepared on one thread. Race frames have one, so they still use several threads and keep the speed of 1.0.5.
- Nothing to set. Speed and picture are meant to be the same as in 1.0.8.

Reported in [#6](https://github.com/Mcm190/FZFr/issues/6). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, with FSR 3.1 at 1080p. A temporary check in 1.0.8 caught the two upscales on the frame where the race ends. With the fix, a championship race ran through its finish and results into the next race, and the log shows that frame prepared on one thread.

- The crash did not happen on this PC before the fix either, because it depends on timing. The fix has not been confirmed on the PC that reported it. If the game still closes at the end of a race, please attach the whole `fzfr.log`.
- Not tested with this version: Windows, DLSS, the Steam Deck, NVIDIA and Intel graphics cards, split screen and online races.

## 1.0.8

**HDR can now be turned off in the menu.**

- **The problem.** When Windows has HDR on for your display, FZFr shows the game in HDR, and many monitors then switch to their HDR mode. Until now the only way to stop that was to edit `fzfr.ini`.
- **The fix.** Open the PC settings (**F1**, **Esc**, or both sticks) and go to **Graphics → Screen → HDR**:
  - **Automatic** (the default) shows the game in HDR when the display is in HDR, as before.
  - **Off** always shows it in SDR.
  - The change applies at once, without a restart. A note under Automatic says whether HDR is in use right now.
- Nothing else changes. Speed and picture are meant to be the same as in 1.0.7.

Reported in [#8](https://github.com/Mcm190/FZFr/issues/8). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT: the new row appears in the Graphics tab with the right note for a display that is not in HDR.

- Switching between HDR and SDR was not tested on an HDR display with this version. The switch uses the same code as the `hdr` setting in `fzfr.ini`, which is unchanged since 1.0.0.
- Not tested with this version: Windows, the Steam Deck, NVIDIA and Intel graphics cards, split screen and online races.

## 1.0.7

**Faster when the processor is the limit: about 7% more fps in our test race.**

| The same race, frame rate not capped | 1.0.6 | 1.0.7 | Change |
| :--- | :---: | :---: | :---: |
| Average | 130.3 fps | 139.9 fps | **+7%** |
| Slowest 1% of frames | 11.4 ms | 10.2 ms | **-11%** |

- **What was slow.** With a fast graphics card, the game can miss 120 fps while neither the card nor the processor looks busy. The game does most of its work on one thread, and everything else waits for it.
- **What changed.** The setup now compiles the game code with stronger optimisation, so that thread finishes each frame sooner.
- **The setup takes a little longer.** Compiling the game code took 78 seconds instead of 52 on the test PC. Run the new setup to get the faster version.
- Nothing to set. If the graphics card is already at its limit, expect little or no change.

Reported in [#3](https://github.com/Mcm190/FZFr/issues/3). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT. For the table, both versions ran the same race three times in turn with a simulated graphics card, so that only the processor set the speed. Separately, with the real graphics card, a full race, its results and most of the next track ran without errors.

- This may not be enough for a steady 120 fps on every PC. The report came from Windows with an NVIDIA card and DLSS, which could not be tested here, so something else may slow it down there too.
- Still below 120? Add the line `trace = perf` to the end of `fzfr.ini` in the game folder, play a race and attach `logs/fzfr.log` to a new issue.
- Windows: the setup's compile step was checked and the game library loads under Wine. The game itself was not played on Windows.
- Not tested with this version: the Steam Deck, NVIDIA and Intel graphics cards, split screen, online races and HDR.
- The rare AMD GPU hang reported in 1.0.2 remains unresolved. It did not occur in these tests.

## 1.0.6

**Fixes a crash on Linux with AMD graphics: the game closed with code 70 during play or while a race loaded.**

- **The crash.** FZFr limits how much memory it gives the graphics card, mostly on PCs with integrated graphics. When a large block of the game's data no longer fitted under that limit, FZFr shared the game's own memory with the graphics card instead. AMD's Linux driver can refuse to work with memory shared that way, and the game closed, even with plenty of RAM free. The log ended with `vkQueueSubmit2 of a part of value ... failed (-4)` or `upload submit failed (-4)`.
- **The fix.** FZFr now frees textures that are no longer used and tries again. If that is not enough, it goes a little over its own limit. On AMD under Linux it no longer shares memory in the way that caused the crash.
- **Clearer crash logs.** When the graphics card stops responding, the reason and the driver's own message now come at the end of `fzfr.log`, where a short excerpt of the log includes them.
- Nothing to set. Speed and picture are meant to be the same as in 1.0.5.

Reported in [#4](https://github.com/Mcm190/FZFr/issues/4). Thank you!

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT. With FZFr's memory limit lowered on purpose, 1.0.5 crashed while a race loaded, with the same error as in the reports. With the fix, the same race ran to its third lap under the same limit. A race with the normal limit also ran without errors.

- The fix has not been confirmed on the PCs that reported the crash. If the game still closes, please attach the whole `fzfr.log` and name your graphics card.
- If the PC runs out of memory completely, the game can still close or miss some graphics.
- Not tested with this version: integrated graphics, the Steam Deck, Windows, NVIDIA and Intel graphics cards, split screen, online races and HDR.
- The rare AMD GPU hang reported in 1.0.2 is a different problem and remains unresolved.

## 1.0.5

![Cuevas del Sol at 120 fps in 4K with FSR Quality, with the performance overlay](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.5/docs/images/fps-120.png)

**Faster races: about 17% more fps at native 4K and 14% more with FSR Quality on the test PC.**

| 4K, ultra, opening track | Before | Now | Change |
| :--- | :---: | :---: | :---: |
| Native 4K | 59.0 fps | 69.4 fps | **+17%** |
| FSR Quality (2560 x 1440 to 4K) | 78.7 fps | 89.8 fps | **+14%** |

- **Drawing uses more processor cores.** A visibility test the game makes every frame kept the preparation of all its draws on one thread. It now runs on several.
- **The graphics card no longer idles between frames.** Each frame waited until the data of the one before was copied back to the game. Now only its last step waits.
- **No more waits for tiny results.** The game reads a few 1 x 1 textures back from the graphics card every frame. Those copies are now made ahead of time.
- **Less repeated work.** A large texture is no longer uploaded again when only unrelated data next to it changed, and calls from the game into FZFr no longer slow each other down when several threads make them.
- Nothing to set: the changes are on by default.

| Cuevas del Sol, 4K with FSR Quality | Opening track, native 4K |
| :---: | :---: |
| ![120 fps in the cave of Cuevas del Sol](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.5/docs/images/fps-120-cave.png) | ![The opening track at native 4K](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.5/docs/images/fps-native-4k.png) |

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT, with the frame rate set to 120 and frame generation off. For the table, the three main changes were switched off and on every half second during the same race, so both columns saw the same track. The fourth was on throughout and is not counted. In a separate 4K race with FSR Quality, all three laps, the results and the start of the next track ran without errors. That next track, Cuevas del Sol, stayed at about 116 to 120 fps.

- The gain depends on the PC and the track. At native 4K the graphics card is now the limit here.
- Not tested with this version: split screen, online races, HDR, NVIDIA and Intel graphics cards, Windows and the Steam Deck. Only two tracks were raced. Please report anything that looks wrong.
- The rare AMD GPU hang reported in 1.0.2 remains unresolved. It did not occur in these tests.

## 1.0.4

![FAST Fusion racing in 21:9](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.4/docs/images/ultrawide.png)

- **Ultrawide.** A new *Aspect ratio* setting offers 16:9, 21:9, 32:9 and *Same as window*. The race shows more of the track on both sides instead of stretching or cropping. Choose *Same as window* on an ultrawide monitor to fill it exactly. The race display, menus and results keep their size in the middle of the picture.
- **120 fps.** *Frame rate* now goes to 120. These are real game frames, not generated ones: the ships move 120 times a second. Physics, steering, boost, jumps and the camera were corrected so a race runs at the same speed and handles like it does at 60.
- Both settings change at once, also during a race. 16:9 and 60 fps stay the default.
- The window size list has 2560 x 1080, 3440 x 1440 and 5120 x 2160.

| 21:9 | The new settings |
| :---: | :---: |
| ![A wall ride in 21:9](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.4/docs/images/ultrawide-track.png) | ![The PC settings over a 21:9 race](https://raw.githubusercontent.com/Mcm190/FZFr/v1.0.4/docs/images/ultrawide-options.png) |

### Testing and limits

Tested on Linux with a Ryzen 7 5800X and a Radeon RX 9070 XT. Races ran at 21:9, through the results and into the next track, and briefly at 32:9. With the same scripted input, speeds and positions at 60 and 120 fps matched closely until the ship touched a wall. At 120 fps the race clock kept pace with a wall clock. Without upscaling, that PC drew about 76 to 86 fps at 3360 x 1440 and 93 to 114 fps at 2520 x 1080 on ultra quality in the opening track.

- 120 fps needs a processor that can run 120 game updates a second. One that cannot will show the race in slow motion: choose 60. Seeing all the frames needs a screen of 120 Hz or more.
- Collisions and other chance events can turn out differently at 120 fps. Some rolling or drifting objects beside the track may move a little faster.
- Not tested with this version: split screen, online races, HDR, NVIDIA and Intel graphics cards, Windows and the Steam Deck. If something looks wrong, go back to 16:9 and 60 fps and please report it.
- Some of the new menu texts are in English in the other languages until they are translated.
- The rare AMD GPU hang reported in 1.0.2 remains unresolved.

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
