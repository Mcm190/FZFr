# FZFr

Static recompilation of FAST Fusion for Windows and Linux

**You need your own legally dumped copy of Fast Fusion v0.** Supply an already readable NUP locally. This project includes no game code, assets, console keys, firmware or official SDK. It does not download games or decrypt protected packages. Keep your dump and generated executables private.

This is an independent project, unaffiliated with Nintendo or Shin’en Multimedia. Game names identify the supported title.

FZFr is an experimental x86-64 recompiler for a **Fast Fusion v0** NUP, title ID `040041E0212AE000`. The Linux build with the runtime starts the game using precompiled CPU blocks, with Lichii and Dynarmic providing the rest of the CPU and console environment. A race has not been verified.

**This version is a hybrid, not yet a full static recompilation.** It still relies on an emulator runtime and its JIT for part of the game. The project is moving to lifting the whole game to C and compiling it natively, with no JIT. See [the plan](recomp/PLAN.md).

## Run a generated Linux build

After generating the executable, keep your source NUP available. For example, if you chose the local folder, launch it with

```
./local/FastFusion
```

On a fresh keyboard profile press **F + H** together for L + R. **A** confirms, **S** goes back, and **M** is Plus. The runtime uses SDL and Vulkan. It creates a portable `user/` folder beside the game for configuration, shader caches and saves. Pick separate output folders for independent profiles. If you move the source, pass its new location to the executable or put it beside the executable with its original filename.

## Generate a new binary

Open `dist/FZFr-with-host-x86_64.AppImage` and select the NUP. The default output for the picker is beside the AppImage. The command line also accepts a path and an optional output filename. Use a new filename for each build.

```
./dist/FZFr-with-host-x86_64.AppImage "/path/to/Fast Fusion.nup" -o ./FastFusion
./FastFusion --verify
./FastFusion
```

If FUSE is unavailable, add `--appimage-extract-and-run` immediately after the AppImage filename. On Linux the picker uses Zenity or KDialog. The command line works without either. The local runtime links against the libraries on this Fedora machine, including SDL3, FFmpeg, Boost, OpenSSL, fmt and Vulkan. Check missing libraries with `ldd local/FastFusion` when moving to another PC.

| Artifact | What it does |
| --- | --- |
| `dist/FZFr-with-host-x86_64.AppImage` | Builds the Linux game with the local Lichii runtime. Use this one to play. |
| `dist/FZFr-x86_64.AppImage` | Standalone Linux compiler and native verification tool. |
| `dist/FZFr-x86_64.exe` | Windows compiler and native verification tool with a file picker. |
| `local/FastFusion.exe` | Windows-format output built with the compiler-only template. Supports verification, lacks gameplay services. |
| `local/FastFusion` | Generated Linux game for the supplied NUP. |
| `local/verification/` | Linux and Microsoft ABI test records and the raw title frame. |

The compiler-only loaders generate executables that verify the embedded code and execute the translated entry branch. A normal launch exits with status 2 when the gameplay runtime is absent. An FZFr-enabled runtime named `fzfr-host` or `fzfr-host.exe` beside a compiler will be used as its output template. Only use templates built from trusted source. A stock emulator executable does not implement this interface.

## Translation and startup

1. The loader checks the package header, title, version, directory bounds, file paths and TOC digest. It decodes Zstandard data, verifies ExeFS content and decodes the NSO segments with raw LZ4 and SHA-256 checks. The optional `--check game.nup` reads and verifies **every** member.
2. The emitter identifies direct branch targets, breaks runs at unsupported operations and emits relocatable x86-64 functions with Xbyak. It covers integer ALU, flags, branches, bitfields and a range of integer and SIMD memory operations. Floating-point arithmetic, many NEON instructions, system instructions and missing entries use Dynarmic at runtime.
3. The new ELF or PE file contains a digest-protected overlay holding the module words, block tables, machine code and path to the original NUP. RomFS assets stay in that NUP. The loader maps writable pages, fills them, then switches them to read/execute for use by the runtime.
4. The Linux runtime binds each module at its actual load address. At block emission it checks the live guest words, calls the matching native function through a small bridge and returns to the dispatcher. Memory access uses runtime callbacks. Single stepping, cycle-counting mode, changed instructions and unsupported entry points use the original JIT. The dispatcher still performs guest decoding and IR optimization on initial lookup. This hybrid design carries runtime overhead.
5. Lichii handles loading, system services, graphics, shader translation, audio and input. Its shader cache warms during play. There is no separate offline shader conversion or prewarming step in this version.

## Build and test

The C++17 compiler needs an x86-64 toolchain, CMake, Ninja and zstd development files. Xbyak is included under `vendor/` with its copyright notice.

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
python3 tests/integration.py build/fzfr "/path/to/game.nup"
```

To add the local Linux runtime, use an existing matching Lichii Ninja build with `compile_commands.json`, the CLI objects and its static libraries.

```
export LICHII="$HOME/GitStuff/Lichii"
python3 runtime/build_host.py "$LICHII/build"
tests/differential.sh "/path/to/game.nup" 0
FF_WIN64=1 tests/differential.sh "/path/to/game.nup" 0
```

The runtime adapter was built against Lichii commit `42783bc7dcb82d8d2bbcd16e8d386d820858f23d`. It compiles edited copies into `build/` and relinks the CLI. The original checkout stays untouched. `tests/boot.sh local/FastFusion` runs an isolated offscreen Vulkan smoke test using the supplied executable and a fresh profile. It needs a driver with `VK_EXT_headless_surface`. The script prints the temporary directory retained for inspection. See [verification notes](VERIFICATION.md) for test scope.

[Build instructions](tools/README.md) describe standalone packaging, cross-compilation and staging the runtime source.

## Local files and distribution

The loaders are packaged without game data. Treat everything under `local/` and any generated output executable as private game content. Keep them out of release archives. The host-enabled AppImage is a machine-specific test build. Before distributing it, prepare the corresponding Lichii and adapter sources, dependency notices and platform libraries. `dist/LICHII-LICENSE.txt` contains Lichii's GPL license. The compiler's dependency notices are in `dist/THIRD_PARTY_NOTICES.txt`.
