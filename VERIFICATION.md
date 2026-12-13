# Local verification

Tests used a privately supplied v0 NUP. Test inputs and generated artifacts
are intentionally excluded from this repository.

- The reader verified the table and all 3,361 members. The compiler
  checked the hashes of all fifteen NSO segments.
- Integration tests exercised spaces in paths, truncated input, a corrupt
  TOC, an existing destination, a mismatched source and an altered output.
- The translator emitted 913,841 blocks covering 3,673,264 of 4,125,880
  aligned text words (89.03%). This static denominator includes padding
  and possible data. It says nothing about time spent in native code.
- Each emitted block was compared against Dynarmic single-step with two
  synthetic states. The Linux and Microsoft x64 ABIs both had zero
  mismatches in general and vector registers, flags, PC and memory traces.
  Sixteen states exercised each synthetic condition and test-bit case.
- The host-enabled Linux build ran with SDL dummy video and a software
  Vulkan device. The title screen and a transition to the main menu
  rendered after L + R input. The menu transition showed streaking and a
  dark vehicle. GPU waits were long on the software driver. No sustained
  race, hardware GPU performance, physical controller or audio playback
  has been verified.
- An early shutdown crash after unsuccessful USB initialization was
  reproduced. The adapter now skips cleanup when initialization fails.
  A short exit test and a subsequent timed Vulkan boot completed without
  that fault.
- The Windows loader cross-compiled to PE32+ and the native entry block was
  exercised using the Microsoft ABI on Linux. Execution in Windows and a
  native Windows build of the integrated gameplay runtime remain unverified.

The example workflow was identified from local setup state and logs.
The new implementation uses a separate CPU emitter and the existing
Lichii runtime. No reference game data, generated code or screenshots
are required to build the compiler.
