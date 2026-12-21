"""Pack a release from the player's folder (build/dist/<target>, after build.py --dist --runtime-only and dist.py): one
file the player opens, FZFr-Setup-<version>-x86_64.AppImage on Linux and FZFr-Setup-<version>-windows.exe on Windows.
Only the runtime, its libraries and setup/ go in, never anything of the game (check_no_game).

Linux: the AppRun starts the setup window from the read-only mount; the game is built in the folder the player picks.
RecompLauncher unpacks the AppImage instead and reads recomplauncher.json in it (launcher_manifest): the same AppRun is
then its setup step and the game, built and saved in the one folder the launcher keeps through updates.
The libraries come from the sysroot the release links against (tools/build/sysroot.py), which lets it start on systems as
old as Debian 11. The packing follows totk-pc-recomp's tools/make_release_linux.py (MIT): appimagetool and the static
type-2 runtime from release tags (no libfuse2 needed on the player's system), pinned by sha256.

Windows: setup_stub.c with the folder packed behind it, Zstandard-compressed. It unpacks once into
%LOCALAPPDATA%\\FZFr\\setup-<version> and starts the setup window there. The compiler and Python need real files.

Usage: uv run tools/build/release.py --target linux|windows [--version 0.1.0]   (default: pyproject.toml's)
       writes build/release/
"""

import argparse
import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build  # noqa: E402  (port_version, WINDOWS: the toolchain)
import sysroot  # noqa: E402
from dist import WIN_DLLS, fetch  # noqa: E402

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "build/release"
PINS = {
    "appimagetool": ("https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage",
                     "ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"),
    "runtime": ("https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64",
                "2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d"),
}  # fmt: skip
# Libraries every desktop has and the AppImage must take from it: glibc, the Vulkan loader (it finds the system's
# drivers), libgcc_s and libstdc++ (the sysroot's is older than any desktop's, and Mesa's drivers need the newer one).
SYSTEM_LIBS = {"libc.so.6", "libm.so.6", "libdl.so.2", "libpthread.so.0", "librt.so.1", "ld-linux-x86-64.so.2",
               "libvulkan.so.1", "libgcc_s.so.1", "libstdc++.so.6"}  # fmt: skip
# The licence files of the libraries bundled (the sysroot's, Debian's copyright files) and of the static zstd.
LICENSES = {"SDL3": "usr/local/share/doc/SDL3/LICENSE.txt", "libopus": "usr/share/doc/libopus0/copyright",
            "libvpx": "usr/share/doc/libvpx6/copyright", "zstd": "usr/local/share/doc/zstd/LICENSE"}  # fmt: skip
GAME_MARKER = "FZFR_RECOMP_" + "GENERATED_FROM_GAME_CODE"
# In licenses/ of both packages: this port's, the one of the engine it is built on, and those of code built into the
# runtime and of the libraries the settings download (libs.tsv)
OWN = {"FZFr-LICENSE.txt": "LICENSE",
       "mkw-recomp-LICENSE.txt": "LICENSE.mkw-recomp",
       "totk-pc-recomp-LICENSE.txt": "runtime/LICENSE.totk-pc-recomp",
       "FidelityFX-LICENSE.txt": "runtime/third_party/ffx_sdk/LICENSE.txt",
       "RenHDrum-LICENSE.txt": "runtime/input/renhdrum_LICENSE-MIT",
       "RecompAchievements-LICENSE.txt": "runtime/third_party/recomp_achievements/LICENSE",
       "cJSON-LICENSE.txt": "runtime/third_party/recomp_achievements/cjson/LICENSE",
       "NotoSansArabic-OFL.txt": "runtime/ui/fonts/LICENSE-NotoSansArabic.txt",
       "NotoSansDevanagari-OFL.txt": "runtime/ui/fonts/LICENSE-NotoSansDevanagari.txt",
       "THIRD_PARTY_NOTICES.txt": "tools/build/THIRD_PARTY_NOTICES.txt"}  # fmt: skip

APPRUN = """#!/bin/sh
# The AppImage's entry (tools/build/release.py): the setup window, from the read-only mount. Its own log and settings go
# to the user's state folder; the game goes where the player says.
here=$(dirname "$(readlink -f "$0")")
if [ "${RECOMPLAUNCHER:-}" = 1 ] && [ -n "${RECOMPLAUNCHER_DATA:-}" ]; then
    # Unpacked by RecompLauncher, which names the one folder for the game, its settings and saves (cfg.c cfg_init)
    if [ "${1:-}" = --recomplauncher ]; then   # its setup step, without a window
        exec "$here/setup/python/bin/python3" -I "$here/setup/src/tools/prepare/prepare.py" --runtime "$here" "$@"
    fi
    exec "$here/FZFr" "$@"   # the game once it is built there, else the setup window (main.c)
fi
export FZFR_GAME_DIR="${XDG_STATE_HOME:-$HOME/.local/state}/fzfr-setup"
mkdir -p "$FZFR_GAME_DIR"
exec "$here/FZFr" "$@"
"""

DESKTOP = """[Desktop Entry]
Type=Application
Name=FZFr Setup
Comment=Builds a native PC version of FAST Fusion from your own copy
Exec=AppRun
Icon=fzfr
Categories=Game;
Terminal=false
"""


def needed(elf: Path) -> list[str]:
    out = subprocess.run(["readelf", "-d", str(elf)], capture_output=True, text=True, check=True).stdout
    return [line.split("[", 1)[1].rstrip("]") for line in out.splitlines() if "(NEEDED)" in line]


def find_lib(name: str) -> Path:
    root, triple = sysroot.SYSROOT, sysroot.TRIPLE
    for d in ("usr/local/lib", f"usr/lib/{triple}", f"lib/{triple}"):
        if (root / d / name).exists():
            return (root / d / name).resolve()
    sys.exit(f"{name}: not in {root} (built with build.py --sysroot?)")


def bundle_libs(exe: Path, lib: Path) -> None:
    """The libraries FZFr needs that are not SYSTEM_LIBS, and theirs, from the sysroot."""
    lib.mkdir()
    todo = [n for n in needed(exe) if n not in SYSTEM_LIBS]
    while todo:
        name = todo.pop()
        if (lib / name).exists():
            continue
        src = find_lib(name)
        shutil.copy2(src, lib / name)
        todo += [n for n in needed(src) if n not in SYSTEM_LIBS]
    print("bundled:", " ".join(sorted(p.name for p in lib.iterdir())))


def check_no_game(root: Path) -> None:
    """The generated C carries GAME_MARKER (recomp/gen.py); setup/src is the repository's sources. NVIDIA's SM86 spec
    neither: the player's setup builds it (sm86/spec/spec.py)."""
    for p in root.rglob("*"):
        if p.name in ("instructions.json", "sm_86_instructions.txt"):
            sys.exit(f"{p}: NVIDIA's SM86 spec in the release")
        if p.suffix in (".nup", ".nca", ".nsp", ".xci", ".keys", ".shdr", ".w3d"):
            sys.exit(f"{p}: a game file in the release")
        if p.is_file() and not p.is_symlink() and p.name != "gen.py" and GAME_MARKER.encode() in p.read_bytes():
            sys.exit(f"{p}: game code in the release")


def launcher_manifest(version: str) -> str:
    """recomplauncher.json for this release: the setup step also gets the version it builds for (main.c
    launcher_game_ready)."""
    manifest = json.loads((ROOT / "tools/build/recomplauncher.json").read_text(encoding="utf-8"))
    manifest["prepare"]["args"] += ["--port", version]
    return json.dumps(manifest, indent=2) + "\n"


def check_glibc(exe: Path) -> None:
    text = subprocess.run(["objdump", "-T", str(exe)], capture_output=True, text=True, check=True).stdout
    found = {w.strip("()").removeprefix("GLIBC_") for w in text.split() if w.startswith("(GLIBC_2.")}
    newest = max((tuple(map(int, v.split("."))) for v in found), default=(0, 0))
    if newest > (2, 31):  # built against the machine's glibc: the AppImage would need that glibc or newer
        sys.exit(f"{exe} needs glibc {'.'.join(map(str, newest))}: build.py --sysroot {sysroot.SYSROOT}")


def linux(dist: Path, version: str) -> Path:
    exe, app = dist / "FZFr", OUT / "AppDir"
    check_glibc(exe)
    shutil.rmtree(app, ignore_errors=True)
    app.mkdir(parents=True)
    shutil.copy2(exe, app / "FZFr")
    shutil.copytree(dist / "setup", app / "setup", symlinks=True)
    bundle_libs(exe, app / "lib")
    (app / "licenses").mkdir()
    for name, rel in OWN.items():
        shutil.copy2(ROOT / rel, app / "licenses" / name)
    for name, rel in LICENSES.items():
        shutil.copy2(sysroot.SYSROOT / rel, app / "licenses" / f"{name}-copyright.txt")
    check_no_game(app)
    (app / "AppRun").write_text(APPRUN)
    (app / "AppRun").chmod(0o755)
    (app / "recomplauncher.json").write_text(launcher_manifest(version), encoding="utf-8")
    (app / "fzfr.desktop").write_text(DESKTOP)
    subprocess.run([sys.executable, str(ROOT / "tools/build/icon.py"), str(app / "fzfr.png")], check=True)
    (app / ".DirIcon").symlink_to("fzfr.png")
    tool, runtime = fetch(*PINS["appimagetool"]), fetch(*PINS["runtime"])
    tool.chmod(0o755)
    out = OUT / f"FZFr-Setup-{version}-x86_64.AppImage"
    # appimagetool is an AppImage itself: extracted and run, no FUSE in a container. Into a .part then renamed: one of
    # the same name may still be mounted
    env = dict(os.environ, ARCH="x86_64", APPIMAGE_EXTRACT_AND_RUN="1")
    part = out.with_name(out.name + ".part")
    subprocess.run([str(tool), "--no-appstream", "--runtime-file", str(runtime), str(app), str(part)], env=env,
                   check=True)  # fmt: skip
    part.replace(out)
    shutil.rmtree(app)
    return out


def windows(dist: Path, version: str) -> Path:
    """setup_stub.exe, then the files as one Zstandard stream of records (u32 path length, u64 size, the path in UTF-8,
    the bytes), then a 32-byte footer: the stream's offset and unpacked size (u64 each), its file count (u32), a zero
    u32 and "FZFRPACK"."""
    from compression import zstd

    tc, obj = build.WINDOWS, ROOT / "build/obj-stub"
    obj.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(ROOT / "tools/build/icon.py"), str(obj / "fzfr.ico")], check=True)
    subprocess.run([tc.windres, "-O", "coff", "-I", str(obj), str(ROOT / "runtime/platform/fzfr.rc"),
                    "-o", str(obj / "rc.o")], check=True)  # fmt: skip
    stub = obj / "stub.exe"
    subprocess.run([tc.cc, "-O2", "-Wall", "-municode", "-mwindows", f'-DVERSION=L"{version}"',
                    *tc.rt_flags, str(ROOT / "tools/build/setup_stub.c"), str(obj / "rc.o"), "-o", str(stub), "-s",
                    f"-L{build.WIN / 'deps/lib'}", "-l:libzstd.a", "-lshell32", "-lole32", "-luuid", "-lgdi32",
                    "-luser32", "-static"], check=True)  # fmt: skip
    files = [(dist / "FZFr.exe", "FZFr.exe"), *((dist / d, d) for d in WIN_DLLS)]
    files += [(ROOT / rel, f"licenses/{name}") for name, rel in OWN.items()]
    deps = ROOT / "build/win/deps/share/licenses"
    files += [(p, f"licenses/{p.relative_to(deps).as_posix()}") for p in sorted(deps.rglob("*")) if p.is_file()]
    check_no_game(dist / "setup")
    files += [(p, p.relative_to(dist).as_posix()) for p in sorted((dist / "setup").rglob("*")) if p.is_file()]
    out = OUT / f"FZFr-Setup-{version}-windows.exe"
    part, total = out.with_name(out.name + ".part"), 0
    with part.open("wb") as f:
        f.write(stub.read_bytes())
        at = f.tell()
        options = {zstd.CompressionParameter.compression_level: 19, zstd.CompressionParameter.nb_workers: os.cpu_count() or 1}
        with zstd.ZstdFile(f, "wb", options=options) as z:
            for p, name in files:
                data, path = p.read_bytes(), name.encode()
                z.write(struct.pack("<IQ", len(path), len(data)) + path + data)
                total += 12 + len(path) + len(data)
        f.seek(0, os.SEEK_END)
        f.write(struct.pack("<QQII", at, total, len(files), 0) + b"FZFRPACK")
    part.replace(out)
    return out


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--target", choices=("linux", "windows"), default="linux")
    ap.add_argument("--version", default=build.port_version(), help="the release's version (default: pyproject.toml's)")
    args = ap.parse_args()
    dist = ROOT / "build/dist" / args.target
    if not (dist / "setup").is_dir():
        sys.exit(f"{dist}/setup missing: uv run tools/build/dist.py --target {args.target} first")
    OUT.mkdir(parents=True, exist_ok=True)
    out = (linux if args.target == "linux" else windows)(dist, args.version)
    print(f"{out}: {out.stat().st_size / 2**20:.0f} MiB")


if __name__ == "__main__":
    main()
