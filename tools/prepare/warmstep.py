"""prepare.py's warm step: FZFr --prewarm, the shader libraries and recorded pipelines of the copy built into the
driver's caches before the first start (runtime/gfx/vk/pipe/vk_pipe_pairs.c). Split from prepare.py, past its size.
Not run on its own.
"""

import os
import re
import subprocess
import sys
import time
from pathlib import Path

from machine import emit

WARM_TIMEOUT = 1800  # FZFr --prewarm: ~10 000 shader libraries compiled cold on every core


def gpu_key(game: Path, runtime: Path | None = None) -> str:
    """FZFr --gpu-key: the GPU and driver the game would run on (vendor:device:pipelineCacheUUID, vk_gpu_check.c), as the
    game folder's fzfr.ini picks it. The warm step fills caches only that driver reads: in its key, a new driver warms
    again, from the start screen (launcher_setup.cpp setup_gpu_changed) instead of the next start compiling every
    pipeline before its window opens (#1034, #1051: 133 s on an RTX 5060). "" when it cannot say (no device, an old
    runtime): the key is then the version's only."""
    exe = (runtime or game) / ("FZFr.exe" if os.name == "nt" else "FZFr")
    try:
        p = subprocess.run([str(exe), "--gpu-key"], env=dict(os.environ, FZFR_GAME_DIR=str(game)), capture_output=True,
                           text=True, timeout=60, check=False)  # fmt: skip
    except (OSError, subprocess.TimeoutExpired):
        return ""
    key = (p.stdout or "").strip()
    return key if p.returncode == 0 and re.fullmatch(r"[0-9a-f]+:[0-9a-f]+:[0-9a-f]{32}", key) else ""


def progress(log: Path) -> tuple[int, int] | None:
    """How far the prewarm says it is (vk_pipe_pairs.c and vk_pipe_keys.c, a line every 2 s), None before it does."""
    try:
        lines = re.findall(rb"prewarm: (\d+) of (\d+) ", log.read_bytes())
    except OSError:
        return None
    return (int(lines[-1][0]), int(lines[-1][1])) if lines else None


def warm(game: Path, runtime: Path) -> bool:
    """FZFr --prewarm, without the game: the shader libraries of every program pair of the copy (pipeline-pairs.bin,
    from the shaders step) compiled into the driver's caches and pipeline-cache.bin, so the first start only loads
    them. Its log is logs/warm.log. A driver that crashes or hangs here does not fail the setup: the prewarm's mark
    (pipeline-keys.prewarm) then skips it at every start on that GPU and driver, and the game builds its pipelines as
    it draws."""
    exe = runtime / ("FZFr.exe" if os.name == "nt" else "FZFr")
    env = dict(os.environ, FZFR_LOG_NAME="warm", FZFR_GAME_DIR=str(game))
    emit("progress", 0, 1)
    ok = False
    log = game / "logs/warm.log"
    log.unlink(missing_ok=True)
    p = subprocess.Popen([str(exe), "--prewarm"], env=env, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    end, code = time.monotonic() + WARM_TIMEOUT, None
    while code is None and time.monotonic() < end:
        try:
            code = p.wait(0.5)
        except subprocess.TimeoutExpired:
            if at := progress(log):
                emit("progress", *at)
    if code is None:
        p.kill()
        p.wait()
        print(f"warm: the pipeline prewarm took over {WARM_TIMEOUT} s; left to the game", file=sys.stderr)
    else:
        if code:
            print(f"warm: the pipeline prewarm failed (exit {code}, {log}); left to the game",
                  file=sys.stderr)  # fmt: skip
        ok = code == 0
    emit("progress", 1, 1)
    return ok
