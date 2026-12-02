# Lightweight virtual kernel driver (SysVAD / WaveRT): design note, not built

Status in 1.28.0.0: **not built.** The project rule is that no Windows kernel-mode driver source is written or changed in this
repository, and a WaveRT miniport would be exactly that. This note records how the console *would* talk to a WaveRT virtual endpoint if
one is ever built (and signed) outside this rule, and which paths the console uses today to get audio in and out of other programs.

## What exists today (no kernel code)

| Path | Direction | How it works | Where |
|---|---|---|---|
| **Program capture (process loopback)** | program -> console | Windows 10 2004+ `ActivateAudioInterfaceAsync` on `VAD\Process_Loopback` with the program's process tree; each program on its own strip (up to 8 at once) | `engine/cpp/include/audiomixer/app_sound.hpp`, `app_capture.hpp`, `native/amixos/src/Apps.*` |
| **WASAPI loopback / recording devices** | Windows output -> console | any Windows recording endpoint (including a loopback of an output) on a strip of its own | `Apps::captureDevice` |
| **Third-party virtual cables** (VB-style "CABLE Input / CABLE Output", Voicemeeter-style endpoints) | either | they are ordinary WASAPI / ASIO endpoints to the console; the endpoint classifier tags them `VIRTUAL` (`endpoint_type.hpp`) and the ASIO identifier tags wrappers (`identifyAsio`) so the lists show what they are | `engine/cpp/src/devices.cpp`, `endpoint_type.hpp` |
| **Audio Mixer ASIO driver** (user mode, in-process COM DLL) | either, for ASIO hosts | `drivers/asio/`, connected to the console through `drivers/common/am_link` | `drivers/README.md` |
| **Console outputs** | console -> anything | STREAM / MONITOR buses (1.28 dual-stream), the master, any bus or a MIX-MINUS feed routed to any output of the open device, which can be a virtual cable's playback side | `Runtime::setOutputRoute` |

So "send the STREAM mix to OBS" today = route the STREAM bus to the playback side of a virtual cable (or of a second interface), and pick
that cable's recording side in OBS. "Hear Discord on the console" = capture the Discord process (process loopback) onto a strip.

## How a WaveRT virtual endpoint would connect (if one is built elsewhere)

A SysVAD-derived WaveRT miniport exposes a render endpoint ("AmF X1 Stream") and a capture endpoint ("AmF X1 Mic"). WaveRT means the
audio engine (audiodg) reads and writes a cyclic buffer that the miniport maps; the driver itself moves no samples in a timer DPC.

1. **Shared ring, not IOCTL per block.** The miniport allocates the WaveRT cyclic buffer and, in addition, a second non-paged section
   that user mode can map read/write through one `DeviceIoControl` at open (`IOCTL_AMFX1_MAP_RING`, returns a section handle). The
   console maps it once and then never calls into the driver per block: it reads the render ring (what Windows apps played into "AmF X1
   Stream") and writes the capture ring (what apps record from "AmF X1 Mic").
2. **Position and clock.** WaveRT reports its position from a register-like counter (`GetPositionRegister` / `GetPacketCount` for
   packet mode). The console treats the endpoint as one more `NetInput`-style pulled source (`Runtime::setAppInput` pattern): its pull()
   copies the frames between the last and the current position, and drifts are absorbed by the same adaptive resampler the program
   capture uses (`app_capture.hpp`), so the virtual endpoint never has to be clocked by the sound card.
3. **Formats.** 48 kHz, 2 channels, 32-bit float in the ring (the engine's own format); the miniport advertises 44.1 / 48 / 96 kHz and
   16 / 24 / 32-bit to Windows and lets audiodg convert.
4. **In the console.** The capture side becomes inputs `kVirtIn..` (like `kAppInBase` / `kIntInBase` in `runtime.hpp`), routable to any
   strip; the render side becomes an output source (like `kSrcMixMinus0`), so the STREAM bus could feed "AmF X1 Mic" directly.
5. **Signing.** A kernel driver must be attestation-signed by Microsoft (Partner Center) and the installer must stay under 25 MB; the
   driver package (sys + inf + cat) is small, but the signing and the HLK run are outside this repository's build.

## Why it is not built

- Project rule: no kernel driver source in this repository.
- The existing paths (process loopback, WASAPI devices, third-party virtual cables, the user-mode ASIO driver) already cover the routing
  the 1.28 features need (STREAM / MONITOR buses, voice-chat isolation, mix-minus feeds) without a kernel component.
