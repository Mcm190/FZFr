<div align="center">
  <img src="docs/images/logo.svg" width="128" alt="FZFr logo">
  <h1>FZFr</h1>
  <p><strong>A 100% native PC static recompilation of FAST Fusion — no emulator, no JIT</strong></p>
  <p>
    <a href="https://github.com/Mcm190/FZFr/releases/latest"><img src="https://img.shields.io/badge/release-v1.0.17-ff4d6d?style=flat-square" alt="Release v1.0.17"></a>
    <img src="https://img.shields.io/badge/type-Static%20Recompilation-00c896?style=flat-square" alt="Static Recompilation">
    <img src="https://img.shields.io/badge/platform-Windows%20%7C%20Linux-1f6feb?style=flat-square" alt="Platforms: Windows and Linux">
    <img src="https://img.shields.io/badge/graphics-Vulkan%201.3-ac162c?style=flat-square" alt="Vulkan 1.3">
    <a href="LICENSE"><img src="https://img.shields.io/badge/license-GPL--3.0-blue?style=flat-square" alt="License: GPL-3.0"></a>
    <a href="https://playported.com/ports/3790-fast-fusion/"><img src="https://playported.com/badge.svg" height="20" alt="Listed on PlayPorted"></a>
  </p>
</div>

**FZFr** is a **full static recompilation** that turns your own copy of **FAST Fusion** into a true native x86-64 PC
program — **no emulator, no JIT, and no external emulator host**. 

- **ARM64 → C → Native x86-64**: Every function in the game's executables (`exefs/`) is statically lifted ahead of time
  into C and compiled with Clang/Zig into a standard native PC binary.
- **SM86 Shaders → GLSL → SPIR-V**: The game's Switch 2 GPU shaders are statically decoded and compiled ahead of time to
  SPIR-V for native **Vulkan 1.3** rendering.
- **Native PC Runtime**: A lightweight C/C++ runtime implements the console OS, audio, input, and NVN2-to-Vulkan
  layer directly on Windows and Linux.

> [!IMPORTANT] 
> **You need your own legally dumped copy of FAST Fusion.** Nothing from the game is in this repository or in the
> downloads: no code, no art, no music, no keys. FZFr does not download games or decrypt them, and will not work without
> a copy you made yourself.

![FAST Fusion running natively on PC at 4K through FZFr](docs/images/gameplay.png)

## Features 

- **Native performance**: Static ARM64-to-C recompilation with native Vulkan 1.3 rendering — up to native **4K**, at 30, 60 or **120 fps**.
- **Ultrawide**: 21:9, 32:9 or the exact shape of your window, with more of the track on both sides.
- **Modern upscaling & display options**: Built-in **AMD FSR 3.1** on every GPU, plus **AMD FSR 4** and **NVIDIA DLSS**
  where supported, frame generation, CAS sharpening, anisotropic filtering, HDR, VSync, and frame rate limits.
- **Seamless in-game PC menu**: Open the PC settings at any time with **F1**, **Esc**, or **both sticks**, or straight
  from the game's own *Options → Graphics* row.
- **Full PC input**: Plug-and-play controller support plus full keyboard, mouse, and button remapping, stick dead zones,
  and localized menus.
- **Self-contained one-click setup**: The release downloads bundle Clang, Zig, Python, shaderc, and every runtime
  library — nothing extra to install.

![FAST Fusion racing in 21:9 through FZFr](docs/images/ultrawide.png)

## Download and play 

1. Download the setup for your system from [**Releases**](https://github.com/Mcm190/FZFr/releases/latest):
   - **Windows**: `FZFr-Setup-1.0.17-windows.exe`
   - **Linux**: `FZFr-Setup-1.0.17-x86_64.AppImage` (`chmod +x` first)
2. Open it, pick your copy of the game (`.nup` or `exefs/` + `romfs/` folders) and a destination folder, then click **Build**.
3. When it finishes, click **Play**, or **Desktop shortcut** to add a launcher icon. From then on, run `FZFr` (`FZFr.exe`
   on Windows) directly from that folder — the setup is no longer needed.

Building takes about 3 minutes on a fast 8-core PC (longer on slower hardware). The setup needs an internet connection
once on first build so it can fetch NVIDIA's shader disassembler specification directly from NVIDIA (which cannot be
redistributed).

<p align="center">
  <img src="docs/images/setup.png" width="760" alt="The FZFr 1.0.0 setup window">
</p>

### With RecompLauncher (Linux)

[RecompLauncher](https://recomplauncher.com) sets FZFr up by itself: pick your copy of the game once, and it builds, starts
and updates FZFr. The game, its saves and its settings stay in `recompdata` inside the launcher's FZFr folder, so after an
update you only press **Play** and **Build Now**. On Windows, use the setup above for now.

If you used FZFr 1.0.15 or older with RecompLauncher, see [Saves and settings](#saves-and-settings) to keep your progress.

### Requirements

| | |
|---|---|
| **Game** | FAST Fusion for Nintendo Switch 2 with the **1.4 update** (`v262144`, title ID `040041E0212AE000`), as a decrypted `.nup` package or `exefs/` and `romfs/` folders |
| **OS** | 64-bit Windows 10 / 11, or Linux with glibc 2.31 or newer |
| **CPU** | x86-64 with AVX2 (Intel Haswell 2013+ / AMD Excavator 2015+) |
| **GPU** | AMD, NVIDIA, or Intel with a Vulkan 1.3 driver |
| **Memory & disk** | 16 GB RAM recommended for building; 8 GB free disk space during build (4 GB once built) |

FZFr 1.0.0 already accepts this game build. Its setup shows the game version as `1.0.0` by mistake.
Setup checks the build ID of `exefs/main` (`e76e60ef4fe21dec`), so a package named `[v0].nup` can still work.

## Options & screenshots

Press **F1** or **Esc**, or click **both sticks** in, to open the PC options at any time. The game's own *Options →
Graphics* row displays your active PC render settings and opens the menu directly.

| In-game Options integration | PC Graphics settings |
| :---: | :---: |
| ![FAST Fusion Options screen showing PC Settings](docs/images/ingame-options.png) | ![The FZFr PC graphics options menu](docs/images/options.png) |

| Starting grid at native 4K | High-speed action |
| :---: | :---: |
| ![FAST Fusion starting grid at native 4K](docs/images/race-grid.png) | ![High-speed racing through the track overpass](docs/images/gameplay-speed.png) |

| Ultrawide, 21:9 | Aspect ratio in the PC settings |
| :---: | :---: |
| ![A wall ride in 21:9](docs/images/ultrawide-track.png) | ![The PC settings over a 21:9 race](docs/images/ultrawide-options.png) |

- Output resolution up to 4K, full screen, window size, VSync, and 30, 60 or 120 fps
- Aspect ratio: 16:9, 21:9, 32:9 or *Same as window*. On an ultrawide monitor choose *Same as window* to fill it exactly
- **AMD FSR 3.1** on every graphics card, **FSR 4** and **NVIDIA DLSS** where supported, with Native AA and quality modes
- On Linux, the setup can build FSR 4 in: choose the folder with your own `amd_fidelityfx_upscaler_vk.so` (AMD
  publishes no Linux build) on its optional *AMD FSR 4* card
- Frame generation, sharpening, anisotropic filtering, and HDR
- Distance fog, motion blur, vignette and chromatic aberration, each switchable under *Options → Graphics*
- Draw distance of trees, rocks and other scenery, from the console's down to 30%
- Shadow resolution: half by default, console, or double
- Recomp Achievements support for [RecompLauncher](https://recomplauncher.com) (101 achievements, with local progress kept in `profile/achievements.json`)
- Key and controller button remapping, stick dead zone, audio volume, and menu language

## Controls

Controllers work as soon as they are connected with their standard layout. On the title screen, press **Q** and **R**
together for **L + R**. Every key and button can be remapped under *Options → Controls*.

| Key | Switch button | In a race |
|---|---|---|
| **W A S D** | Left stick | Steer; move in menus |
| **Space**, **Enter**, or **E** | A | Accelerate; confirm in menus |
| **Left Shift** or **Backspace** | B | Back in menus |
| **V** | X | Switch phase (blue or orange) |
| **R** | R | Boost |
| **Q** | L | Jump |
| **Z** or **Right mouse** | ZL | Lean left |
| **F** or **X** | ZR | Lean right |
| **1 2 3 4** | D-pad left, up, right, down | Change camera; move in menus |
| **Tab** | + | Pause |
| **Arrow keys** or **Mouse** | Right stick | |
| **Left mouse** | Y | Not used in a race |
| **M** | − | Not used in a race |
| **Left Ctrl** + **C** | Both sticks pressed | Open the PC options |

| Key | PC shortcut |
|---|---|
| **F1** or **Esc** | Open or close the PC options |
| **F5** | Pause |
| **F10** | Cycle performance overlay |
| **F11** | Toggle full screen |

## Saves and settings

Both live inside your built game folder: `profile/` holds your saves and `fzfr.ini` holds your settings. Rebuilding into
the same folder keeps them intact.

RecompLauncher on Linux uses its own game folder, `recompdata`, since FZFr 1.0.16. To move there from a folder you built
yourself:

1. If you picked FZFr under **Manage → Game Executable**, clear that choice, then run Easy Setup once.
2. Before the first **Play**, copy `profile/` and `fzfr.ini` from your old game folder into `recompdata`.

## Troubleshooting

- Logs are saved inside your game folder: `logs/setup.log` for the build step and `logs/fzfr.log` for the game.
- Only FAST Fusion 1.4 (`v262144`) is currently supported.
- Please do not attach game files, built executables, or extracted assets to issues.

## Build from source

See [docs/building.md](docs/building.md) for instructions on building the release packages or a development build from source.

## Credits

**FZFr is built on [mkw-recomp](https://github.com/adriadam10/mkw-recomp) by Adrià
([@adriadam10](https://github.com/adriadam10)).** The recompiler, the Switch 2 runtime, the shader translator, and the PC
options menu all come from that project, adapted here to FAST Fusion. Thank you for making it and sharing it under the
MIT licence (kept in [LICENSE.mkw-recomp](LICENSE.mkw-recomp)).

mkw-recomp itself builds on [totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp) and many other projects —
the full list is in [CREDITS.md](CREDITS.md).

## Legal

FZFr is an independent fan project. It is not made, endorsed, or supported by Nintendo or Shin'en Multimedia. FAST Fusion
and Nintendo Switch are trademarks of their respective owners and are named only to identify compatibility. Use FZFr only
with a game you legally own, and do not share your copy or the program built from it.

The code is licensed under the [GNU GPL v3](LICENSE), except for the third-party components listed in
[CREDITS.md](CREDITS.md), which retain their respective licences.
