# Building both loaders offline

Use a Linux x86-64 host with Bash, GNU coreutils, binutils, CMake, Ninja and the
following unpacked tools. The versions below match the local smoke tests.

- Zig 0.17.1 Linux x86-64 distribution including its `lib` tree and `LICENSE`.
- Zstandard source tree at `3d97916bd97538fe5464c5cc36c4e92329ad074d` (1.5.8).
  The script compiles only the common and decompression source files.
- The executable x86-64 appimagetool 1.9.1 AppImage with SHA-256
  `ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0`.
  Its own type-2 runtime is reused so packaging needs neither FUSE nor a download.

From the project root, point the script at these three local inputs.

```sh
export ZIG=/path/to/zig/zig
export ZSTD_SRC=/path/to/zstd
export APPIMAGETOOL=/path/to/appimagetool-x86_64.AppImage
tools/release.sh
(cd dist && sha256sum --check SHA256SUMS)
```

The script cross-compiles both targets with Zig. The Linux loader links
statically with musl. The Windows console program uses Windows system DLLs
including the Universal CRT. The script tests the packaged Linux binary and
prints the Windows PE format and imported DLLs. Test the Windows build on a
Windows system with `FZFr-x86_64.exe --self-test` before publishing.
On Linux systems without FUSE, use
`./dist/FZFr-x86_64.AppImage --appimage-extract-and-run --self-test`.

The standard build creates `dist/FZFr-x86_64.AppImage`, `dist/FZFr-x86_64.exe`,
`dist/THIRD_PARTY_NOTICES.txt` and `dist/SHA256SUMS`. Distribute the notices
alongside the executable. Only the Linux image embeds its own copy.
No game or cache directory is read during packaging.

For a local Linux test, set `FZFR_HOST` to the path of an executable runtime
adapter. This produces `FZFr-with-host-x86_64.AppImage` and
`SHA256SUMS-with-host` instead of the standard Linux image and checksum list.
The adapter is copied next to `AppRun` as `fzfr-host`. Supply its dependencies
on the host system. The standard notices only cover the loader.

## Generate a Microsoft ABI test binary on Linux

Run `tools/cross_windows.sh "/path/to/game.nup" ./FastFusion.exe` after
packaging. This uses the PE compiler as its template and runs the emitted
entry block with GCC's Microsoft x64 calling convention. Supply
`FZFR_WIN_HOST` to use a matching host-enabled Windows template.
When moving the result to Windows, supply the NUP path again.

## Stage the complete runtime for a native build

`python3 runtime/stage_host.py /path/to/Lichii /path/to/new-directory`
creates a new local checkout at the tested revision, applies the same adapter
to that copy and adds the compiler objects to its CLI target. The source
path must be a Git checkout containing the revision. This step has been
tested on Linux. The Windows compilation step remains unverified.

From a Windows x64 developer shell with the dependencies listed by the staged
Lichii project, use its normal clang-cl build settings with the CLI enabled.
A starting configuration is

```powershell
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DCMAKE_LINKER=lld-link -DENABLE_QT=OFF -DLICHII_CMD=ON -DLICHII_TESTS=OFF -DLICHII_USE_BUNDLED_SDL3=ON -DENABLE_WERROR=OFF
cmake --build build --target lichii-cmd
```

Keep the generated CLI and its required DLLs together. The modified CLI
itself acts as an FZFr compiler with an integrated runtime. To use it as
the separate Windows loader's template, copy it as `fzfr-host.exe` beside
`FZFr-x86_64.exe`. Keep the runtime DLLs available beside the output game.
