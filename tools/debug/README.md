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

For timing tests, `FZFR_DEBUG_RENDER_FPS=25` caps the renderer at 25 FPS while leaving the selected
game frame rate in place. The debug log counts game presents and interval ticks every two seconds.
