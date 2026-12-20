"""Build the player's PC game from their own copy: prepare.py is what the setup window's Build button runs
(runtime/ui/launcher/setup_window.cpp).

Steps, each skipped when the folder already has its result:
  check     the copy (loose exefs/ and romfs/, a .nup or a .nx package), its version and that its files read back
  exefs     the game's program files copied
  romfs     the game's data files copied
  generate  the ARM64 code translated to C (recomp/gen.py)
  compile   that C compiled into fzfrgame.so / fzfrgame.dll with the package's compiler (gamecode.py)
  shaders   the GPU programs translated to SPIR-V (shaderstep.py)
  warm      the pipelines built into the driver's cache, so the first race does not stutter (warmstep.py)
  install   the runtime and its libraries copied in as FZFr / FZFr.exe, and the work files removed

The result is a folder that runs by itself: start FZFr in it.

Output: one event per line on stdout, for the window: "step <name>", "progress <done> <total>", "skip <name>", "done",
"error <code> <detail>". The window has its own text for each code: nogame (no game in the folder or file), encrypted
(exefs/main is not a decrypted NSO), version (a build this port does not know), romfs (files missing), space (the drive
is too full), source (a package that does not open), fsr4 (no FSR 4 library at the path --fsr4 gave), failed (a tool's
message) and io (the system's). logs/setup.log in
the game folder has everything the tools said. Exit codes: 0 done, 1 failed, 2 bad command line.

--recomplauncher: run as RecompLauncher's setup step (tools/build/recomplauncher.json). stdout has its lines instead
("progress 0.4 text", "wrong-input game why"), the runtime stays in the launcher's install folder, and without --source
the game is built again from the copy an earlier setup left in --game.

Usage: python prepare.py --source DIR|FILE.nup --game DIR [--runtime DIR] [--jobs N] [--target linux|windows]
                         [--fsr4 DIR|FILE] [--port VERSION] [--recomplauncher]
"""

import faulthandler
import sys
from pathlib import Path

STALL_S = 120


def _early_log() -> bool:
    """logs/setup.log opened before anything else runs, and after two minutes without an event the Python stack of each
    thread written to it, so a setup that hangs says where. True when the log is open."""
    try:
        game = Path(sys.argv[sys.argv.index("--game") + 1]).absolute()
        (game / "logs").mkdir(parents=True, exist_ok=True)
        sys.stderr = open(game / "logs/setup.log", "w", encoding="utf-8", buffering=1)  # noqa: SIM115
    except ValueError, IndexError, OSError:
        return False
    print(f"setup: started, Python {sys.version.split()[0]}, {sys.executable}", file=sys.stderr)
    faulthandler.dump_traceback_later(STALL_S, repeat=True, file=sys.stderr)
    return True


_LOGGED = _early_log()

import argparse  # noqa: E402
import hashlib  # noqa: E402
import json  # noqa: E402
import os  # noqa: E402
import platform  # noqa: E402
import shutil  # noqa: E402
import ssl  # noqa: E402
import subprocess  # noqa: E402
import time  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]  # the repository, or the package's setup/src
sys.path.insert(0, str(ROOT / "tools/build"))
import build  # noqa: E402  (game_id: the same game code as build.py's)

sys.path.insert(0, str(Path(__file__).resolve().parent))
import machine  # noqa: E402
from gamecode import DamagedSource, compile_game, cpu_level  # noqa: E402
from gamecopy import BUILD_BYTES, check_space, clear_dir, copy_tree, remove_stale, romfs_bytes, tree_bytes  # noqa: E402
from gamesource import check, is_nx, package_key, unpack, verify_package  # noqa: E402
from machine import (  # noqa: E402
    Failed,
    children_cpu,
    default_cc,
    default_glslc,
    emit,
    environment,
    hold_awake,
    hold_lock,
    mem_available_gb,
    mem_gb,
    own_children,
    run,
    shader_jobs,
)
from nup import Nup  # noqa: E402
from shaderstep import PACK_VERSION, PAIRS_VERSION, ensure_pack, shaders, shipped, translator_key  # noqa: E402
from versions import Version  # noqa: E402  (build.py put recomp/ on the path)
from warmstep import gpu_key, warm  # noqa: E402

PREP_VERSION = 1  # bump when a step's output changes meaning: every step runs again
STATE = "setup-state.json"
READY = "setup-ready"  # only in a folder whose setup finished; holds --port (main.c launcher_game_ready)
STEPS = ("exefs", "romfs", "generate", "compile", "shaders", "warm", "install")
GENERATOR = [*sorted((ROOT / "recomp").glob("*.py")), *sorted((ROOT / "recomp").glob("patches-*.txt"))]
COMPILER = [*GENERATOR, ROOT / "tools/build/build.py", ROOT / "tools/prepare/gamecode.py"]
LIBRARY = {"linux": "fzfrgame.so", "windows": "fzfrgame.dll"}
FSR4_LIB = "amd_fidelityfx_upscaler_vk.so"  # the name the runtime looks for (vk_tmp_ffx.cpp FSR4_LIB)
ELF_MACHINE = {"x86_64": 62, "amd64": 62, "aarch64": 183, "arm64": 183}
PROGRAM = {"linux": "FZFr", "windows": "FZFr.exe"}

if _LOGGED:
    machine.STALL_S = STALL_S  # every event restarts the stack dump's wait (machine.emit)


def code_key(files: list[Path]) -> str:
    """The files that make a step's output, so a new version of them runs the step again."""
    h = hashlib.sha256()
    for f in shipped(files):
        h.update(f.read_bytes())
    return h.hexdigest()[:16]


def load_state(game: Path) -> dict:
    try:
        s = json.loads((game / STATE).read_text(encoding="utf-8"))
    except OSError, ValueError:
        s = {}
    if not isinstance(s, dict) or s.get("version") != PREP_VERSION or not isinstance(s.get("done"), dict):
        s = {"done": {}}
    return s


def save_state(game: Path, state: dict) -> None:
    state["version"] = PREP_VERSION
    tmp = game / (STATE + ".tmp")
    tmp.write_text(json.dumps(state, indent=1), encoding="utf-8")
    tmp.replace(game / STATE)


def forget_missing(state: dict, keys: dict[str, str], game: Path, target: str) -> None:
    """A step whose result is gone (a folder emptied or moved since) runs again."""
    done = state["done"]
    romfs = game / "romfs"
    for step, there in (
        ("exefs", (game / "exefs/main").is_file()),
        ("romfs", romfs.is_dir() and any(romfs.iterdir())),
        ("compile", (game / LIBRARY[target]).is_file() and (game / "fzfrgame.id").is_file()),
        ("shaders", (game / "spirv").is_dir() and (game / "pipeline-pairs.bin").is_file()),
        ("warm", (game / "spirv/shaders.pack").is_file()),
    ):
        if not there:
            done.pop(step, None)
    # install removes the generated C: a compile that has to run again needs it
    if done.get("compile") != keys["compile"] and not (game / "setup-work/generated/layout.json").is_file():
        done.pop("generate", None)


def ca_file() -> str | None:
    """pip's bundled certificates when this Python finds none of the system's (a minimal Linux, NixOS, a Windows store it
    cannot read), for the NVIDIA tool the shaders step downloads; else None."""
    if os.environ.get("SSL_CERT_FILE"):
        return None
    try:
        if ssl.create_default_context().cert_store_stats().get("x509_ca"):
            return None
    except OSError:
        pass
    for pat in ("lib*/python3*/site-packages/pip/_vendor/certifi/cacert.pem",
                "Lib/site-packages/pip/_vendor/certifi/cacert.pem"):  # fmt: skip
        for pem in Path(sys.prefix).glob(pat):
            return str(pem)
    return None


def copy_exefs(src: Path, game: Path, runtime: Path, version: Version) -> None:
    out = game / "exefs"
    if is_nx(src):
        clear_dir(out, src)
        unpack(runtime, src, game, "exefs")
    elif src.is_file():
        nup = Nup(src)
        nup.extract("exefs", out, lambda d, t: emit("progress", d, t), verify_existing=True)
        remove_stale(out, src, set(nup.files("exefs")), version.name)
    else:
        files = sum(1 for p in src.iterdir() if p.is_file() and not p.name.startswith("."))
        copy_tree(src, out, files, version.name)


def copy_romfs(src: Path, game: Path, runtime: Path, version: Version, state: dict, key: str) -> None:
    """The game's data as loose files. A copy cut short goes on where it stopped; one over another version's files
    compares their bytes."""
    out = game / "romfs"
    if is_nx(src):
        clear_dir(out, src)
        unpack(runtime, src, game, "romfs")
        return
    verify = state.get("romfs_copy_in_progress", key) != key
    state["romfs_copy_in_progress"] = key
    save_state(game, state)
    if src.is_file():
        nup = Nup(src)
        nup.extract("romfs", out, lambda d, t: emit("progress", d, t), verify_existing=verify)
        remove_stale(out, src, set(nup.files("romfs")), version.name)
    else:
        copy_tree(src, out, version.romfs_files, version.name, verify_existing=verify)
    del state["romfs_copy_in_progress"]


def generate(exefs: Path, work: Path, jobs: int, v: Version) -> None:
    run([sys.executable, str(ROOT / "recomp/gen.py"), "--exefs", str(exefs), "--out", str(work / "generated"),
         "--jobs", str(jobs), "--patches", str(v.patches)])  # fmt: skip


# RecompLauncher's text for each step, and the share of a first setup's time it ends at
LAUNCHER_STEPS = {
    "check": ("Checking your copy", 0.01),
    "exefs": ("Copying the game's program", 0.01),
    "romfs": ("Copying the game's data", 0.04),
    "generate": ("Translating the game's code", 0.12),
    "compile": ("Compiling the game", 0.78),
    "shaders": ("Translating the shaders", 0.95),
    "warm": ("Preparing the graphics driver's cache", 0.99),
    "install": ("Finishing", 1.0),
}


def launcher_lines():
    """This script's events as the lines RecompLauncher reads from a setup step (its docs/DEVELOPERS.md, prepare)."""
    (text, end), start = LAUNCHER_STEPS["check"], 0.0

    def line(event: object, *values: object) -> str | None:
        nonlocal text, start, end
        if event in ("step", "skip") and values[0] in LAUNCHER_STEPS:
            names = list(LAUNCHER_STEPS)
            i = names.index(values[0])
            text, end = LAUNCHER_STEPS[values[0]]
            start = LAUNCHER_STEPS[names[i - 1]][1] if i else 0.0
            return f"progress {end if event == 'skip' else start:.4f} {text}"
        if event == "progress":
            done, total = int(values[0]), int(values[1])
            part = min(1.0, max(0.0, done / total)) if total else 0.0
            return f"progress {start + (end - start) * part:.4f} {text}"
        return "progress 1 Setup complete" if event == "done" else None

    return line


def launcher_failure(code: str, why: str, picked: bool) -> None:
    """The reason last, in one line. A copy the player picked that does not suit sends them back to pick another."""
    why = " ".join(why.split())
    wrong = picked and code in ("nogame", "encrypted", "version", "romfs", "source")
    print(f"wrong-input game {why}" if wrong else why, flush=True)


def install(game: Path, runtime: Path, work: Path, target: str) -> None:
    """The runtime beside the game code it loads, under a name and with its libraries, so the folder is the whole game.
    Files are written beside and renamed: on Linux a game still running keeps its old one, on Windows the copy fails
    with the system's message that the file is in use."""
    files = [Path(PROGRAM[target])]
    if target == "windows":
        files += [p.relative_to(runtime) for p in sorted(runtime.glob("*.dll")) if p.name != LIBRARY[target]]
    else:
        files += [p.relative_to(runtime) for p in sorted((runtime / "lib").glob("*"))]
    files += [p.relative_to(runtime) for p in sorted((runtime / "licenses").rglob("*")) if p.is_file()]
    if runtime.resolve() != game.resolve():
        for n, rel in enumerate(files):
            out = game / rel
            out.parent.mkdir(parents=True, exist_ok=True)
            part = out.with_name(out.name + ".part")
            shutil.copy2(runtime / rel, part)
            part.replace(out)
            emit("progress", n + 1, len(files))
    if target == "windows":
        # AMD FSR 3.1 is the default upscaler (cfg.c): on Linux it is built into the binary, on Windows AMD's signed
        # FidelityFX DLLs sit beside FZFr.exe. Fetch them now so FSR 3.1 works on first launch; non-fatal offline
        # because the in-game Graphics settings can download them later (libs_fetch.cpp).
        import libs

        try:
            fetched = libs.ensure("fsr3", game, "windows", quiet=True)
            if fetched:
                print(f"install: fetched FSR 3.1 ({', '.join(fetched)})", file=sys.stderr)
        except Exception as e:
            print(f"install: could not fetch FSR 3.1 ({e}); the in-game Graphics menu can download it later",
                  file=sys.stderr)  # fmt: skip
    shutil.rmtree(work, ignore_errors=True)


def find_fsr4(given: Path, target: str) -> Path:
    """Linux's FSR 4 library from --fsr4: the file itself, or a folder that has amd_fidelityfx_upscaler_vk.so in it (as
    a fsr4-vk build unpacks, with licenses/ beside it). AMD publishes none for Linux, so it is the player's own; it has
    to be a 64-bit ELF shared object for this machine, else the game would only say so at its first race."""
    if target != "linux":
        raise Failed(
            "FSR 4's own library is for Linux: on Windows FSR 4 comes with FSR 3.1's files", "fsr4", str(given)
        )
    lib = given / FSR4_LIB if given.is_dir() else given
    try:
        with open(lib, "rb") as f:
            head = f.read(20)
    except OSError:
        raise Failed(f"no {FSR4_LIB} in {given}", "fsr4", str(given)) from None
    machine_id = ELF_MACHINE.get(platform.machine().lower())
    if (len(head) < 20 or head[:4] != b"\x7fELF" or head[4] != 2 or head[5] != 1
            or int.from_bytes(head[16:18], "little") != 3
            or (machine_id and int.from_bytes(head[18:20], "little") != machine_id)):  # fmt: skip
        raise Failed(f"{lib} is not a 64-bit Linux library for {platform.machine()}", "fsr4", str(lib))
    return lib


def set_ini(ini: Path, section: str, key: str, value: str) -> None:
    """key = value in [section] of fzfr.ini, the rest of the file as it was: the key's line replaced, else a line added
    after the section's last setting, else the section added at the end."""
    try:
        lines = ini.read_text(encoding="utf-8").splitlines()
    except FileNotFoundError:
        lines = []
    cur, at, hit = None, None, None
    for i, line in enumerate(lines):
        t = line.strip()
        if t.startswith("[") and t.endswith("]"):
            cur = t[1:-1].strip().lower()
            if cur == section and at is None:
                at = i + 1
        elif cur == section and t and not t.startswith(("#", ";")):
            at = i + 1
            if t.split("=", 1)[0].strip().lower() == key:
                hit = i
    if hit is not None:
        lines[hit] = f"{key} = {value}"
    elif at is not None:
        lines.insert(at, f"{key} = {value}")
    else:
        lines += ([""] if lines and lines[-1].strip() else []) + [f"[{section}]", f"{key} = {value}"]
    tmp = ini.with_name(ini.name + ".part")
    tmp.write_text("\n".join(lines) + "\n", encoding="utf-8")
    tmp.replace(ini)


def install_fsr4(game: Path, lib: Path) -> None:
    """The player's FSR 4 library into the game folder, where the game looks for it (vk_tmp_fsr4_library_path), with the
    licenses/ that came with it, and FSR 4 made the upscaler: the game falls back to FSR 3.1 on a card it cannot run on."""
    out = game / FSR4_LIB
    if lib.resolve() != out.resolve():
        part = out.with_name(out.name + ".part")
        shutil.copy2(lib, part)
        part.replace(out)
    licenses = lib.parent / "licenses"
    if licenses.is_dir() and licenses.resolve() != (game / "licenses").resolve():
        for f in sorted(p for p in licenses.rglob("*") if p.is_file()):
            dest = game / "licenses" / f.relative_to(licenses)
            dest.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(f, dest)
    set_ini(game / "fzfr.ini", "display", "temporal", "fsr4")
    print(f"install: FSR 4 from {lib}, temporal = fsr4", file=sys.stderr)


def check_game(game: Path, runtime: Path, target: str) -> None:
    """The finished program, in runtime, loads its game library: a setup that says it is done leaves a game that
    starts."""
    if (target == "windows") != (os.name == "nt"):
        return
    p = subprocess.run([str(runtime / PROGRAM[target]), "--check-game"], env=dict(os.environ, FZFR_GAME_DIR=str(game)),
                       capture_output=True, text=True, errors="replace", timeout=120, check=False)  # fmt: skip
    if p.returncode:
        print(p.stdout, p.stderr, file=sys.stderr)
        why = [line for line in (p.stdout + p.stderr).splitlines() if "FATAL" in line]
        raise Failed(why[0] if why else f"the finished game does not start (exit {p.returncode})")


def main() -> None:
    # The tools this starts (gen.py, translate.py and their workers) must not load another Python's modules through the
    # player's PYTHONPATH or PYTHONHOME
    for k in [k for k in os.environ if k.startswith("PYTHON")]:
        del os.environ[k]
    os.environ["OPENBLAS_NUM_THREADS"] = "1"  # else numpy reserves memory per hardware thread in every worker
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--source", type=Path, help="the folder with exefs/ and romfs/, or the package")
    ap.add_argument("--game", type=Path, required=True, help="the folder the game is built in")
    ap.add_argument("--runtime", type=Path, help="the folder of FZFr / FZFr.exe (default: --game)")
    ap.add_argument("--jobs", type=int, default=0, help="parallel jobs (default: from cores and memory)")
    ap.add_argument("--cc", help="the C compiler command (default: the package's zig cc, else clang)")
    ap.add_argument("--glslc", help="(default: the package's, else glslc on PATH)")
    ap.add_argument("--target", choices=("linux", "windows"), default="windows" if os.name == "nt" else "linux")
    ap.add_argument("--fsr4", type=Path, help="Linux: the player's FSR 4 library, or the folder it is in; copied into "
                    "the game and made the upscaler")  # fmt: skip
    ap.add_argument("--port", default="", help="the FZFr version this builds for, kept in the finished folder")
    ap.add_argument("--recomplauncher", action="store_true", help="run as RecompLauncher's setup step")
    args = ap.parse_args()
    if not args.source and not args.recomplauncher:
        ap.error("--source is required")
    if args.recomplauncher:
        machine.stdout_line = launcher_lines()
    own_children()
    hold_awake()
    if ca := ca_file():
        os.environ["SSL_CERT_FILE"] = ca
    # the chosen spelling of the path is kept: resolving a short link can pass the system's path limit
    game = args.game.absolute()
    src = args.source.absolute() if args.source else game  # RecompLauncher's keeps_copy: exefs/ and romfs/ are there
    runtime = args.runtime.resolve() if args.runtime else game
    (game / "logs").mkdir(parents=True, exist_ok=True)
    if getattr(sys.stderr, "name", "") != str(game / "logs/setup.log"):
        sys.stderr = open(game / "logs/setup.log", "w", encoding="utf-8", buffering=1)  # noqa: SIM115
    print(f"setup: {' '.join(sys.argv)}", file=sys.stderr)
    lock = hold_lock(game)  # noqa: F841 (held until exit)
    state = load_state(game)
    state["source"] = str(src)
    save_state(game, state)  # the window knows the folder again by this file, also after a setup that failed

    # 60 % of the memory, or what is free when that is less: a compile takes ~0.5 GB, a generate worker ~0.7 GB
    budget = min(mem_gb() * 0.6, mem_available_gb())

    def fit(gb: float) -> int:
        return args.jobs or max(1, min(os.cpu_count() or 1, int(budget / gb)))

    jobs, gen_jobs = fit(0.5), fit(0.7)
    print(f"machine: {os.cpu_count()} threads, {mem_gb():.1f} GB, {jobs} compile and {gen_jobs} generate jobs, "
          f"{sys.platform}\nenv: {environment(game)}", file=sys.stderr)  # fmt: skip
    t_all = t_step = time.monotonic()
    step, work = "check", game / "setup-work"
    try:
        emit("step", "check")
        cc = args.cc.split() if args.cc else default_cc(game, args.target)
        glslc = args.glslc or default_glslc(game)
        fsr4 = find_fsr4(args.fsr4.absolute(), args.target) if args.fsr4 else None  # before the long steps
        exefs_src, romfs_src, version = check(src, game, runtime)
        done = state["done"]
        if (vkey := package_key(romfs_src)) and done.get("verify") != vkey:
            verify_package(runtime, romfs_src)  # a damaged package stops here, not in the middle of a race
            done["verify"] = vkey
        keys = {
            "exefs": version.name,
            "romfs": version.name,
            "generate": f"{build.game_id()} {version.name} {code_key(GENERATOR)}",
            "compile": f"{build.game_id()} {version.name} {args.target} {code_key(COMPILER)} {cpu_level()}",
            "shaders": f"{version.name} {translator_key()}",
            "warm": f"{build.game_id()} {version.name} {translator_key()} pairs{PAIRS_VERSION} pack{PACK_VERSION}",
        }
        if gpu := gpu_key(game, runtime):
            keys["warm"] += f" gpu {gpu}"
        forget_missing(state, keys, game, args.target)
        need = 0
        if done.get("romfs") != keys["romfs"]:
            need += max(romfs_bytes(romfs_src) - tree_bytes(game / "romfs"), 0)
        if done.get("compile") != keys["compile"]:
            need += BUILD_BYTES
        check_space(game, need)
        ready = game / READY
        ready.unlink(missing_ok=True)  # from here the folder changes: cut short, it is not a finished game

        for step in STEPS:
            key = keys.get(step)
            if key and done.get(step) == key:
                emit("skip", step)
                continue
            emit("step", step)
            t_step, c_step = time.monotonic(), children_cpu()
            if step == "exefs":
                copy_exefs(exefs_src, game, runtime, version)
            elif step == "romfs":
                copy_romfs(romfs_src, game, runtime, version, state, key)
            elif step == "generate":
                generate(game / "exefs", work, gen_jobs, version)
            elif step == "compile":
                try:
                    compile_game(game, game / "exefs", work, cc, args.target, jobs)
                except DamagedSource as e:
                    # a write that did not reach the disk whole: once more, with a quarter of the jobs
                    print(f"{e}: generating and compiling again with fewer jobs", file=sys.stderr)
                    emit("step", "generate")
                    generate(game / "exefs", work, max(1, gen_jobs // 4), version)
                    emit("step", "compile")
                    compile_game(game, game / "exefs", work, cc, args.target, max(1, jobs // 4))
            elif step == "shaders":
                shaders(game / "exefs", game / "romfs", game, work, glslc, args.jobs or shader_jobs(), cc)
            elif step == "warm":
                ensure_pack(game / "spirv")
                if not warm(game, runtime):
                    key = None  # tried again by the next setup
            elif step == "install":
                if args.recomplauncher:  # the launcher starts, and updates, the runtime in its install folder
                    shutil.rmtree(work, ignore_errors=True)
                else:
                    install(game, runtime, work, args.target)
                if fsr4:
                    install_fsr4(game, fsr4)
                check_game(game, runtime if args.recomplauncher else game, args.target)
            if key:
                done[step] = key
            save_state(game, state)
            print(f"time: {step} {time.monotonic() - t_step:.1f} s, cpu {children_cpu() - c_step:.1f} s",
                  file=sys.stderr)  # fmt: skip
        ready.write_text(args.port + "\n", encoding="utf-8")
        print(f"time: setup {time.monotonic() - t_all:.1f} s", file=sys.stderr)
        emit("done")
    except Failed as e:
        print(f"time: {step} failed after {time.monotonic() - t_step:.1f} s\nfailed: {e}", file=sys.stderr)
        emit("error", e.code, e.detail)
        if args.recomplauncher:
            launcher_failure(e.code, str(e), args.source is not None)
        sys.exit(1)
    except OSError as e:
        emit("error", "io", e)
        if args.recomplauncher:
            launcher_failure("io", f"The setup could not read or write a file: {e}", False)
        sys.exit(1)


if __name__ == "__main__":
    sys.stdout.reconfigure(encoding="utf-8", errors="backslashreplace")  # the window reads its event pipe as UTF-8
    main()
