# Credits

## mkw-recomp

FZFr started from [mkw-recomp](https://github.com/adriadam10/mkw-recomp) by Adrià 
([@adriadam10](https://github.com/adriadam10)), at commit `ae0b507`. The generator in `recomp/`, the runtime in `runtime/`,
the shader translator in `sm86/`, the tools in `tools/`, the in-game menu and its translations in `i18n/` are that
project's work, changed here for FAST Fusion. MIT licence: [LICENSE.mkw-recomp](LICENSE.mkw-recomp).

Many comments in the code give a date, an issue number or a measurement. Most were written in mkw-recomp about the game
that project runs, and are kept because they explain why the code is as it is.

## Projects mkw-recomp and FZFr use code or ideas from

| Project | Where | Licence |
|---|---|---|
| [totk-pc-recomp](https://github.com/valentderah/totk-pc-recomp), with its Linux port by wdiasjunior | The first version of `recomp/` and `runtime/` | MIT, `recomp/LICENSE.totk-pc-recomp`, `runtime/LICENSE.totk-pc-recomp` |
| LAS Recomp, MacNativeGames, d2r-mobile, nxnative | Parts of the runtime that came through totk-pc-recomp: the NVN front end, the Vulkan back end, the CPU ASTC decoder, the spin-loop search | MIT |
| [Savage Wind Recomp](https://github.com/Revivedx/SavageWindRecomp) | Controller icons, the options rows, shader control flow, the FidelityFX Linux port | MIT |
| mkw-neo (seedds) | Switch 2 controllers over Bluetooth, touch screen | MIT |
| MKW-THWOMP | Several fixes and the overlay's frame-time lows | MIT |
| [RenHDrum](https://github.com/trzz1214/RenHDrum) | HD vibration, `runtime/input/renhdrum*` | MIT or Apache-2.0, `runtime/input/renhdrum_LICENSE-MIT` |
| [nvsass-disassembler](https://github.com/reoLantern/nvsass-disassembler) | `sm86/decode`, `sm86/spec` | MIT, beside the files |
| [DocumentSASS](https://github.com/0xD0GF00D/DocumentSASS) | `sm86/spec` | MIT, beside the files |
| [Ryujinx](https://git.ryujinx.app) | Shader header layout (`sm86/translate/frontend/program.py`) | MIT |

## Libraries

| Library | Where | Licence |
|---|---|---|
| [Dear ImGui](https://github.com/ocornut/imgui) | `runtime/third_party/imgui` | MIT |
| [AMD FidelityFX SDK](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) | `third_party/FidelityFX`, `runtime/third_party/ffx_sdk`, `runtime/shaders/ffx` | MIT |
| [bc7enc](https://github.com/richgel999/bc7enc_rdo) | `runtime/third_party/bc7enc` | MIT |
| [NXFormat](https://github.com/fab918/nxformat) | `runtime/third_party/nxformat` | MIT |
| [Recomp Achievements](https://github.com/elripalda/RecompAchievements) | `runtime/third_party/recomp_achievements` | Recomp Achievements License 1.0 (or GPL-3.0 in FZFr) |
| [cJSON](https://github.com/DaveGamble/cJSON) | `runtime/third_party/recomp_achievements/cjson` | MIT |
| Nunito, Roboto, Noto Sans Arabic, Noto Sans Devanagari | `runtime/ui/fonts` | Their licences are beside the files |
| SDL 3, Opus, libvpx, Zstandard, libusb, Vulkan headers, Vulkan Memory Allocator, xxHash | Linked or used when building; not in this repository | Zlib, BSD, LGPL-2.1 (libusb), Apache-2.0, MIT |

The setup also carries [CPython](https://www.python.org) ([python-build-standalone](https://github.com/astral-sh/python-build-standalone)),
[NumPy](https://numpy.org), [lz4](https://github.com/python-lz4/python-lz4), [Zig](https://ziglang.org),
[LLVM](https://llvm.org) clang and [shaderc](https://github.com/google/shaderc), each under its own licence.
`tools/build/THIRD_PARTY_NOTICES.txt` covers the optional libraries the options download.
