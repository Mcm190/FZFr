#!/usr/bin/env bash
# Run the generated Linux game in a fresh, disposable profile. Optionally
# supply EDEN_NX2_KEY_SCRIPT for an input sequence or VK_DRIVER_FILES to
# select a Vulkan ICD with VK_EXT_headless_surface.
set -euo pipefail
exe=$(realpath "${1:?Pass the generated FastFusion executable}")
testdir=$(mktemp -d)
echo "Test directory $testdir"
cd "$testdir"
cp "$exe" FastFusion
mkdir -p user/config
cat >user/config/sdl2-config.ini <<'INI'
[Renderer]
backend\default=false
backend=1
resolution_setup\default=false
resolution_setup=3
[Audio]
output_engine\default=false
output_engine=3
INI
export SDL_VIDEO_DRIVER=dummy SDL_AUDIO_DRIVER=dummy FZFR_OFFSCREEN=1
export EDEN_NX2_FPS_LOG=1 EDEN_NX2_FRAME_DUMP="$testdir/frames"
export EDEN_NX2_FRAME_DUMP_AT=${EDEN_NX2_FRAME_DUMP_AT:-55}
ulimit -c 0
timeout --kill-after=3 "${BOOT_SECONDS:-80}" ./FastFusion >run.log 2>&1 || {
    status=$?
    if [[ $status != 124 && $status != 137 ]]; then tail -20 run.log; exit "$status"; fi
}
grep -ao 'FZFr native blocks on this thread: 1000000' run.log |head -1
grep 'composite image' user/log/eden_log.txt |head -1
grep '"kind":"summary"' frames/manifest.jsonl
ls frames/*_present_*.png
