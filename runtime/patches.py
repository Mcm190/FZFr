"""Edits applied exclusively to private copies of the Lichii sources."""
emit = "A64EmitX64::BlockDescriptor A64EmitX64::Emit(IR::Block& block) noexcept {"
load = "process.LoadModule(system.Kernel(), std::move(codeset), load_base);"
backend = 'if (void* hwnd ='
patches = [
    ("/drivers/gc_adapter.cpp", "libusb_exit(ctx);",
     "if (init_result == 0) libusb_exit(ctx);"),
    ("/emu_window/emu_window_sdl3_vk.cpp", backend,
     'if (std::getenv("FZFR_OFFSCREEN")) { window_info.type = Core::Frontend::WindowSystemType::Headless; } else ' + backend),
    ("/drivers/udp_client.cpp", "void UDPClient::ReloadSockets() {",
     "void UDPClient::ReloadSockets() {\n    if (!Settings::values.enable_udp_controller.GetValue()) return;"),
    ("/backend/x64/a64_emit_x64.cpp", emit, emit + '\n#include "emit.inc"'),
    ("/core/loader/nso.cpp", load, 'ff::bindModule(name, load_base, process.GetProgramId());\n    ' + load)
]

def apply(path, text, spec):
    suffix, anchor, replacement = spec
    if not str(path).replace(chr(92), "/").endswith(suffix) or text.count(anchor) != 1:
        raise ValueError(f"Unexpected Lichii layout in {path}")
    return '#include "adapter.hpp"\n' + text.replace(anchor, replacement)
