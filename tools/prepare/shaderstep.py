"""The shaders step of prepare.py: the SM86 spec built here from NVIDIA's nvdisasm, then the game's shaders extracted
from the RomFS and translated to SPIR-V; and the step's key.

Why apart: prepare.py holds the order of the steps and their keys; this step drives its own tools. Not run on its own.
"""

import hashlib
import json
import sys
from pathlib import Path

from machine import Failed, crt_spec, run, tool_env

ROOT = Path(__file__).resolve().parents[2]  # the repository, or the package's setup/src
SHIPPED = ROOT / "FILES"  # the package's sources, one relative path per line (tools/build/dist.py)
sys.path.insert(0, str(ROOT / "tools/shaders"))
import pack  # noqa: E402  (spirv/shaders.pack)
import pipeline_pairs  # noqa: E402  (MAGIC, VERSION: the format the runtime of this package reads)

PAIRS_VERSION = pipeline_pairs.VERSION
PACK_VERSION = pack.VERSION


def shipped(files: list[Path]) -> list[Path]:
    """The files of a key that this package ships: a package unzipped by hand over an older one (#50's update) kept
    the files the new one moved or dropped, and they changed the keys (18/11/2026: 0.1.13's sm86/translate/flow.py,
    moved to frontend/, made the update redo the shaders). A source checkout has no list: every file counts. Paths are
    compared resolved: the AppImage's setup/ is a symlink into its mount and ROOT is resolved, so a file named through
    the symlink was not under it (#632: a setup run through the game folder's setup/ stopped at check)."""
    if not SHIPPED.is_file():
        return files
    names = set(SHIPPED.read_text(encoding="utf-8").splitlines())
    return [f for f in files if f.resolve().relative_to(ROOT).as_posix() in names]


def translator_key() -> str:
    """The shader step's key: every file the translation's output depends on (the translator, the decoder, extract.py
    and translate.py), as translate.py's translator_hash minus the spec, which this step builds. With translate.py
    alone, an update that changed only sm86/translate kept the old SPIR-V (#26: 0.1.7's translator fixes and the
    position default never reached a set-up game)."""
    h = hashlib.sha256()
    files = sorted((ROOT / "sm86/translate").rglob("*.py")) + sorted((ROOT / "sm86/decode").rglob("*.py"))
    for f in shipped([*files, ROOT / "tools/shaders/extract.py", ROOT / "tools/shaders/translate.py"]):
        h.update(f.read_bytes())
    return h.hexdigest()[:16]


def ensure_pack(spirv: Path) -> None:
    """spirv/shaders.pack written again when the shaders step changed the folder after it, or none is there: the boot
    prewarm reads every program from it, 0.7 s instead of 24 s with the file cache cold on the Windows PC (prep-pack,
    18/11/2026). For the warm step, whose FZFr --prewarm already reads it; a few seconds."""
    if spirv.is_dir() and not pack.current(spirv):
        n, size = pack.pack(spirv)
        print(f"warm: {n} programs packed, {size / 2**20:.0f} MiB", file=sys.stderr)


def spec_loads(spec: Path) -> bool:
    """Whether the decoder accepts this spec (0.3 s). Until 0.1.12 a capture the parser rejected still left its
    instructions.json behind, and every later setup failed on it in translate.py (issue #325)."""
    sys.path.insert(0, str(ROOT / "sm86/decode"))
    import sass_spec  # noqa: PLC0415 - sm86/decode is not a package

    try:
        sass_spec.Spec(str(spec))
    except (ValueError, KeyError, TypeError) as e:
        print(f"{spec} is broken ({type(e).__name__}: {str(e)[:200]}): building it again", flush=True)
        return False
    return True


def sm86_spec(game: Path, work: Path, cc: list[str]) -> Path:
    """The spec translate.py decodes with: a source checkout's own build/sm86, else built into the work folder."""
    for spec in (ROOT / "build/sm86/instructions.json", work / "sm86/instructions.json"):
        if spec.is_file() and spec_loads(spec):
            return spec
    crt = crt_spec(game, cc)  # spec.py links a DLL too on Windows: without it, zig builds its libc there (issue #2)
    run(spec_command(work, cc, crt))
    return work / "sm86/instructions.json"


def spec_command(work: Path, cc: list[str], crt: Path | None) -> list[str]:
    """spec.py's command line; the compiler goes as JSON, whose paths may have spaces (issue #29)."""
    return [sys.executable, str(ROOT / "sm86/spec/spec.py"), "--out", str(work / "sm86"), "--cache",
            str(work / "nvidia"), "--cc", json.dumps(cc), *(["--crt", str(crt)] if crt else [])]  # fmt: skip


def shaders(exefs: Path, romfs: Path, game: Path, work: Path, glslc: str, n: int, cc: list[str]) -> None:
    """spirv/ and pipeline-pairs.bin into the game folder, with n workers."""
    spec = sm86_spec(game, work, cc)
    sh = work / "shaders"
    run([sys.executable, str(ROOT / "tools/shaders/extract.py"), "--romfs", str(romfs), "--exefs", str(exefs),
         "--out", str(sh)])  # fmt: skip
    # every program pair of the copy, for the warm step and the boot's prewarm (runtime/gfx/vk/pipe/vk_pipe_pairs.c)
    run([sys.executable, str(ROOT / "tools/shaders/pipeline_pairs.py"), "--shaders", str(sh), "--out",
         str(game / "pipeline-pairs.bin")])  # fmt: skip
    while True:
        print(f"shaders: translate.py with {n} workers", file=sys.stderr)
        try:
            run([sys.executable, str(ROOT / "tools/shaders/translate.py"), "--shaders", str(sh),
                 "--out", str(game / "spirv"), "--glslc", glslc, "--no-validate", "--progress", "--jobs", str(n),
                 "--spec", str(spec)], env=tool_env(glslc), progress_prefix="progress")  # fmt: skip
            break
        except Failed as e:
            # a worker the system ended for its memory breaks the whole pool: what is translated stays, and half the
            # workers need half the memory
            if "BrokenProcessPool" not in str(e) or n == 1:
                raise
            n = max(1, n // 2)
    for p in (game / "spirv").glob("*.glsl"):  # the runtime reads .spv and .res.json; the GLSL only made them
        p.unlink()
