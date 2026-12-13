#!/usr/bin/env python3
"""Prepare a separate Lichii source build, including Windows support."""
import argparse
from pathlib import Path
import shutil
import subprocess
from patches import apply, patches

revision = "42783bc7dcb82d8d2bbcd16e8d386d820858f23d"
root = Path(__file__).resolve().parent.parent
parser = argparse.ArgumentParser()
parser.add_argument("checkout", type=Path)
parser.add_argument("destination", type=Path)
args = parser.parse_args()
dest = args.destination.resolve()
if dest.exists():
    parser.error("Choose a new staging directory")
subprocess.run(["git", "clone", "--local", "--no-checkout", "--no-hardlinks",
                str(args.checkout.resolve()), str(dest)], check=True)
subprocess.run(["git", "checkout", "--detach", revision], cwd=dest, check=True)
src = dest / "src"
for spec in patches:
    path, = [f for f in src.rglob(Path(spec[0]).name) if f.as_posix().endswith(spec[0])]
    path.write_text(apply(path, path.read_text(encoding="utf8"), spec), encoding="utf8")
    shutil.copy(root / "runtime/adapter.hpp", path.parent)
    if path.name == "a64_emit_x64.cpp":
        shutil.copy(root / "runtime/emit.inc", path.parent)

# FZFr owns main and supplies the embedded package path to SDL. Windows
# normally reparses the process command line, losing that path.
cmd = src / "lichii_cmd"
path = cmd / "lichii.cpp"
text = path.read_text(encoding="utf8")
start = text.index("#ifdef _WIN32\n    int argc_w;")
end = text.index("    SdlConfig config{lp.config_path}", start)
text = text[:start] + """    Core::LaunchParams lp = Core::ParseLaunchParams(state->system, argc, argv, nullptr);
""" + text[end:]
text = text.replace("#define SDL_MAIN_USE_CALLBACKS 1",
                    "#define SDL_MAIN_NOIMPL 1\n#define SDL_MAIN_USE_CALLBACKS 1")
text += """
extern "C" int ff_lichii_main(int argc, char** argv) {
    SDL_SetMainReady();
    return SDL_EnterAppMainCallbacks(argc, argv, SDL_AppInit, SDL_AppIterate, SDL_AppEvent, SDL_AppQuit);
}
"""
path.write_text(text, encoding="utf8")
shutil.copytree(root / "src", cmd / "fzfr")
shutil.copytree(root / "recomp", cmd / "fzfr", dirs_exist_ok=True)
shutil.copytree(root / "vendor", cmd / "fzfr/vendor")
shutil.copy(root / "runtime/adapter.hpp", cmd / "fzfr")
with (cmd / "CMakeLists.txt").open("a", encoding="utf8") as f:
    f.write("""
add_library(fzfr_objects OBJECT fzfr/aot.cpp fzfr/nup.cpp fzfr/main.cpp fzfr/image.cpp)
set_target_properties(fzfr_objects PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED YES)
target_compile_definitions(fzfr_objects PRIVATE FF_HOST)
target_include_directories(fzfr_objects BEFORE PRIVATE fzfr/vendor)
target_link_libraries(fzfr_objects PRIVATE zstd::zstd)
target_sources(lichii-cmd PRIVATE $<TARGET_OBJECTS:fzfr_objects>)
set_target_properties(lichii-cmd PROPERTIES LINK_FLAGS_RELEASE "" WIN32_EXECUTABLE FALSE)
if(WIN32)
    target_link_libraries(lichii-cmd PRIVATE comdlg32 shell32 user32)
endif()
""")
print("Staged runtime source in", dest)
