#!/usr/bin/env python3
"""Relink an existing Lichii Ninja build with FZFr. The dependency tree stays read-only."""
import argparse
import concurrent.futures
import json
from pathlib import Path
import shlex
import subprocess
from patches import patches, apply

root = Path(__file__).resolve().parent.parent
parser = argparse.ArgumentParser()
parser.add_argument("lichii_build", type=Path)
parser.add_argument("--output-dir", type=Path, default=root / "build")
args = parser.parse_args()
build = args.lichii_build.resolve()
out = args.output_dir.resolve()
out.mkdir(parents=True, exist_ok=True)
if not (out / "libffcore.a").exists():
    raise SystemExit("Build ffcore with CMake first")
commands = json.loads((build / "compile_commands.json").read_text())

def run(argv):
    subprocess.run(argv, cwd=build, check=True)

def compile_adapter(spec):
    suffix = spec[0]
    job, = [x for x in commands if x["file"].endswith(suffix)]
    path = Path(job["file"])
    text = path.read_text()
    copy = out / path.name
    copy.write_text(apply(path, text, spec))
    obj = copy.with_suffix(".o")
    cmd = shlex.split(job["command"])
    cmd[cmd.index("-o")+1] = str(obj)
    cmd[cmd.index(str(path))] = str(copy)
    run(cmd + ["-I" + str(root / "runtime"), "-I" + str(path.parent)])
    return str(obj)

with concurrent.futures.ThreadPoolExecutor(2) as pool:
    objects = list(pool.map(compile_adapter, patches))
link = subprocess.check_output(["ninja", "-t", "commands", "eden-cli"], cwd=build, text=True)
cmd = shlex.split(link.splitlines()[-1])
if cmd[:2] != [":", "&&"] or cmd[-2:] != ["&&", ":"]:
    raise SystemExit("Unexpected Ninja link rule")
cmd = [x for x in cmd[2:-2] if not x.startswith("-Wl,--dependency-file=")]
cmd[cmd.index("-o")+1] = str(out / "fzfr-host")
index, = [i for i,x in enumerate(cmd) if x.endswith("/lichii.cpp.o")]
renamed = out / "frontend.o"
run(["objcopy", "--redefine-sym", "main=ff_lichii_main", cmd[index], str(renamed)])
cmd[index] = str(renamed)
# The window object is a direct linker input, unlike the static libraries.
cmd = [x for x in cmd if not x.endswith("/emu_window_sdl3_vk.cpp.o")]
run([cmd[0], "-std=c++17", "-O2", "-DFF_HOST", "-I" + str(root / "runtime"), "-I" + str(root / "recomp"),
     "-c", str(root / "src/main.cpp"), "-o", str(out / "host.o")])
cmd[1:1] = objects + [str(out / "host.o"), str(out / "libffcore.a")]
run(cmd)
print(out / "fzfr-host")
