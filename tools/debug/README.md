# Track testing on Linux

From the repo root, build the local executable with the same paths you use for a normal source build.
For example, with a prepared sysroot and extracted game files under `local/`, run

```sh
python3 tools/build/build.py --debug --sysroot build/sysroot --exefs local/exefs --romfs local/romfs
```

The debug executable uses `build/profile-debug` by default. To unlock the three leagues and all 15 tracks,
run this once **before** launching it. Replace `build/profile` with an existing profile that has a save.

```sh
python3 tools/debug/unlock_tracks.py build/profile
```

The helper copies the account ID and save into a new directory. It refuses to overwrite an existing
directory. To use another destination, supply it as the second argument and pass the same path to
`FZFr-debug --profile`.

## Follow an AI ship

```sh
FZFR_DEBUG_FOLLOW_AI=1 build/FZFr-debug --play
```

Select a race as usual. The game drives the local ship with its own AI while the camera follows it.
You still control menus and can pause or advance past results. Use a test profile because the game
can save race results. Omit the environment variable to drive manually.

## Race timing

With turbo off, try `FZFR_DEBUG_RENDER_FPS=24` with `FZFR_FPS=60`, then `FZFR_FPS=30`. The debug cap
limits rendering independently of the selected rate. In a race, expect about 24 game presents and
60 game ticks per second in the debug log. Check that ten seconds on the race timer take ten seconds
on a wall clock. Repeat with `FZFR_FRAMEGEN=2 FZFR_TRACE=present` to check the roughly 48 Vulkan
presents per second separately. The display's refresh rate can affect how evenly they appear.

The engine runs up to four fixed updates per picture, eight with `FZFR_FPS=120`. Sustained rates below
15 FPS or a CPU that cannot run the 60 (or 120) updates per second can still cause slowdown. Long stalls reset the schedule. Set
`FZFR_FRAME_SKIP=0` at launch to compare the original fixed cadence. This patch requires regenerating
the game code and rebuilding the runtime.

To check the scheduler with a simulated clock, run from the repository root with an existing `build/` directory.

```sh
clang -Iruntime/core/base -Iruntime/core/hacks -Iruntime/cpu tools/debug/frame_step_test.c runtime/core/boot/game.c -o build/frame_step_test
build/frame_step_test
```

## Comparing texture upload costs

For a fullscreen 4K comparison, set these variables for a debug race with a fresh test profile.
Use a new path for the frame log on each run.

```sh
FZFR_FULLSCREEN=1 FZFR_RESOLUTION=2160 FZFR_QUALITY=ultra FZFR_FPS=120 \
FZFR_TEMPORAL=fsr3 FZFR_TEMPORAL_QUALITY=quality FZFR_FRAMEGEN=off \
FZFR_TEX_TAIL=ab FZFR_AB=0.5 FZFR_TRACE=perf FZFR_FRAMES=build/texture-test.tsv \
FZFR_DEBUG_FOLLOW_AI=1 build/FZFr-debug --profile build/texture-test.profile --play
```

For native 4K, change both temporal settings to `FZFR_TEMPORAL=off FZFR_TEMPORAL_QUALITY=native`.
Check the output and 3D picture dimensions in the video log. With FSR Quality, expect 2560×1440
rendering and 3840×2160 output.

During racing, compare `interval_us` and `tex_us` between `ab=0` and `ab=1` within each two-second
window. The four half-second periods run in A, B, B, A order. A uploads whenever a page was
written. B uses the default optimization, comparing the texture bytes when only its last shared
page was written. Exclude loading screens and screenshots. The GPU averages in the log cover
60 frames each and can span both settings.
