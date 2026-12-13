# Moving to a full static recompilation

The current build is a hybrid. `aot.cpp` translates part of the game to x86-64
ahead of time. Lichii's JIT (Dynarmic) runs the remaining instructions and
dispatches every block, and Lichii supplies the console services and graphics.
This is being replaced. The target design has no JIT and no emulator:

1. **Lift** every function in `main`, `subsdk0`, `subsdk1` and `sdk` to C, one C
   function per game function, on the user's PC from the user's own dump.
2. **Compile** that C with Clang into a native library for Linux or Windows.
3. **Run** it on a native runtime that replaces the kernel, the SDK functions
   and the NVN2 graphics API, which is drawn with Vulkan.

The planned base is [mkw-recomp](https://github.com/adriadam10/mkw-recomp) (MIT,
reviewed at `ae0b50731bdca40d0b715ead23feabf640d0cad8`), whose lifter comes from
totk-pc-recomp and LAS Recomp (both MIT). Keep their licence files and notices
with any code taken from them.

## What has been checked

Symbols were read from a local v0 dump. No generated C has been built or run.

- `main`, `subsdk0` and `subsdk1` import 822 distinct symbols. `sdk` defines 783
  and the other game modules 4. The remaining 35 are Vulkan functions.
  `subsdk1` exports the NGX (DLSS) entry points, so they probably belong to it.
- `main` contains 728 distinct `nvn*` names. The runtime's tables lack 24: the
  bootstrap function, which it handles separately, `nvnPrivate0`, and 22
  `nvnProgramBuilder*` functions. A name being present does not show that the
  game calls it, or that the runtime's version is complete.
- 60 of the imports already have a host replacement in that runtime. The rest
  would run as recompiled SDK code unless they reach a console service.

## Open work

- Lift all modules and count unsupported instructions and unresolved jumps.
- Replace the Mario Kart World version table, patches and fixed addresses.
- Check `nn::audio` renderer, save data, controller and `nn::streamplay` paths,
  which Fast Fusion uses differently.
- Work out the `.shdr` files in RomFS and translate their shaders to SPIR-V.
- Stub or replace DLSS, since `subsdk1` expects an NVIDIA driver.
- Graphical setup (choose dump, choose output folder, progress) and an in-game
  menu opened by a key or both sticks, with resolution and display options.
- Remove `runtime/`, the Lichii patches and the block emitter once the new build
  reaches a race.
