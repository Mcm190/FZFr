# Building from source

You need your own dump of FAST Fusion 1.4 (`v262144`) to build the game. Building only the setup program needs none.

## How it works

1. `recomp/gen.py` reads the game's program files (`exefs/`) and writes one C function for each ARM64 function. Changes to
   the game, such as the PC options in its menu, are in `recomp/patches-fastfusion.txt`.
2. Clang compiles that C. Nothing is translated while the game runs.
3. `sm86/` and `tools/shaders/` translate the game's graphics programs to SPIR-V.
4. `runtime/` is the part that stands in for the console: memory, threads, files, sound, controllers, and NVN2 graphics on
   Vulkan.

| Folder | What is in it |
|---|---|
| `recomp/` | ARM64 to C |
| `sm86/` | Graphics programs to GLSL and SPIR-V |
| `runtime/` | The PC side of the game, its options menu and the setup window (`runtime/ui/launcher`) |
| `tools/prepare/` | What the setup window's Build button runs |
| `tools/build/` | Building the runtime and packing the downloads |
| `i18n/` | Translations of the menu and the setup |

## The downloads

On Linux with clang, lld, ninja, cmake, pkgconf, 7-Zip and Python 3.14:

```sh
# Linux
python3 tools/build/sysroot.py
python3 tools/build/build.py --dist --runtime-only --sysroot build/sysroot
python3 tools/build/dist.py
python3 tools/build/release.py

# Windows, cross-compiled
python3 tools/build/windeps.py
python3 tools/build/build.py --target windows --dist --runtime-only
python3 tools/build/dist.py --target windows
python3 tools/build/release.py --target windows
```

Both need the Vulkan Memory Allocator 3.4.0 header in `build/vma/vk_mem_alloc.h`. The results are in `build/release/`.
Every download these scripts make is checked against a fixed SHA-256.

The AppImage also carries `tools/build/recomplauncher.json`, which
[RecompLauncher](https://github.com/elripalda/RecompLauncher/blob/main/docs/DEVELOPERS.md) reads to set the game up. When
you support another game version, update the build ID and the label in it.

## The game, for development

```sh
python3 recomp/gen.py --exefs DUMP/exefs
python3 tools/build/build.py --exefs DUMP/exefs --romfs DUMP/romfs
build/FZFr --exefs DUMP/exefs --romfs DUMP/romfs --profile local/profile --boot
```

The C, the shaders and the program made from your dump stay in `build/` and `local/`, which git ignores. They contain the
game: do not share them.

## Publishing a release

Update the project version in `pyproject.toml`, the README badge and filenames, and add a matching
`## X.Y.Z` entry to `CHANGELOG.md`. Push the changes to `main`.

In **Actions → Release → Run workflow**, select `main`. Leave **Publish** unchecked for a test build
or check it to create the version tag and publish both installers. Alternatively, pushing a matching
`vX.Y.Z` tag runs the publishing workflow automatically. Use one method per version.

The workflow checks the sources and timing tests, then builds the two runtime-only packages on
separate Linux runners. After both succeed, the publishing job checks their headers and creates the
release with the changelog entry and `SHA256SUMS.txt`. Test builds stay in Actions for seven days.
