# Native host migration

The Windows x64 host combines project-specific bridges with the
`xboxrecomp` runtime. The submodule pins the validated CTTR integration commit.
Its unpublished toolkit changes are included as Git patches with exact commit
recovery; see setup and development overrides in [README.md](README.md).
Original-file hashes
are in [GAME_FILES.md](GAME_FILES.md). Toolkit paths such as `src/kernel/`
below refer to that separate dependency unless explicitly described as local.

The graphics/audio migration measurements below describe earlier development
builds. Later renderer work and uncapped measurements are recorded in
[PERFORMANCE.md](PERFORMANCE.md). Historical 30 FPS results are not the current
frame-rate limit, and test results below have not been rerun for this doc review.

## Current project integration

`src/pc_settings.c` persists Display, Audio, Controls, and Performance settings
in `%LOCALAPPDATA%/CTTR/settings.ini`. `src/pc_menu_bridge.c` exposes those pages
inside the original Preferences menu; `play.ps1 -Settings` opens the standalone
editor. Explicit launcher flags override saved settings. Aspect changes require
a new game launch.

`src/frame_pacing.c` paces the guest producer with an optional 1-1000 FPS cap;
zero, the default, means Unlimited. Generated-code instrumentation skips the
console's park render wait while retaining its logical setting. Native DXGI
VSync remains independent. Normal play uses continuous real time, with
`RECOMP_DETERMINISTIC_CLOCK=1` available for diagnostic timing. The launcher
enables a single-guest-CPU lock to serialize guest execution across host threads.

`src/gpu_poll_wait.c` wakes the executor and uses `WaitOnAddress` for busy flush
acknowledgement while retaining the guest completion test. Optional
`CTTR_GPU_PUSH_BUFFER_FACTOR=2` or `4` enlarges the guest DMA ring and submission
interval, with a retry at original sizes on allocation failure; this is not a
default launcher setting.

Four controller ports and split-screen HUD fitting are supported. The content
bridges implement an optional file overlay, added menu entries, PSP training,
and separate progress for extra courses; see [EXTRA_CONTENT.md](EXTRA_CONTENT.md).
Imported assets and generated game code remain ignored local data. A complete
playthrough of every area, race, and multiplayer mode remains unverified.

## Graphics implemented

Normal `play.ps1` and direct EXE launch enable D3D11 rendering, direct DXGI
flip-model presentation and deferred guest-fence framebuffer readback.
`-NativeGraphics` is retained as an explicit alias. `-SoftwareRaster`,
`-GpuRaster` and `-GpuPresent` select diagnostic compatibility modes.

The renderer owns native color/depth textures. Guest fences acknowledge
submitted host work without copying pixels to RAM. Actual CPU access to a
GPU-owned framebuffer faults into a synchronized publication callback.
Both contiguous and tiled aliases are protected. Native memcpy accesses are
covered as well as generated loads/stores. One recursive host lock serializes
the immediate context and CPU fault resolver. CPU writes publish first, then
invalidate residency so the next GPU draw sees the changed bytes.

Tests cover actual GPU rendering, reads/writes through both file-mapping
aliases, a reader on another thread, retained depth/stencil, texture feedback,
resource-size changes, and streaming vertex-buffer discard/wrap/append order.
The four GPU test configurations and four software raster configurations pass.

Native presentation samples the resident texture with a fullscreen GPU draw.
CPU-produced/alternate movie surfaces can upload to the same swap chain.
GDI remains the compatibility presentation path. Frame captures request an
explicit CPU publication and therefore add a readback while enabled.

NV2A notification and queued-DPC dispatch now wake a prepared host worker by
event; they no longer wait for the worker's periodic 10 ms timer timeout.
The original ISR/DPC still determines the guest-visible completion.

Vertex uploads append with WRITE_NO_OVERWRITE into an 8 MB streaming buffer.
WRITE_DISCARD occurs at wrap, instead of renaming the largest allocation for
every small draw. Hardware culling is disabled by default. The missing-half-
triangles regression was caused by triangle-strip parity in expansion to
triangle lists; parity is fixed and checked through the backend regression.

Native GPU clears, CopyRects and a 16-entry cache of render surfaces now avoid
all steady-state framebuffer readbacks in the park. CopyRects retains partial
rectangles, pitches, overlap snapshots and the original alpha-format rules.
Depth updates correctly require depth testing to be enabled; a standing write
mask on an untested postprocess pass does not modify zeta.

`nv2a_gpu_vsh.c` translates the verified microcode encoding to cached native
D3D11 vertex shaders. Both paired instruction units read before writing.
Programs with guest constant side effects or unknown instructions fall back
to CPU execution. Unlit fixed-function transforms use the same compiler;
lit fixed-function vertices retain the existing lighting implementation.
`RECOMP_GPU_VSH=0` disables both native transform paths; `RECOMP_GPU_FFP=0`
disables only fixed-function lowering. Hardware culling remains disabled.

A fixed-function lowering regression initially collapsed rendering into the
top-left corner: writing destination fields overwrote the reciprocal source
selector. The generator now ORs those fields, and the exact generated program
is checked against expected positions and actual GPU output. Full-window park
rendering is restored. Vertex tests also compare 56 instruction combinations
with CPU-interpreted results, including the paired RCC/viewport epilogue.

DXT1/3/5 block data uploads directly as BC1/2/3 rather than repeatedly decoding
every texel on the CPU. A 512-entry texture cache has a 256 MiB allocation
budget shared by CPU source snapshots and GPU storage; sampler settings do not
duplicate image storage. Exact source-byte comparisons validate cache reuse
and detect in-place changes. Native BC palette interpolation has small
hardware-dependent differences from the old integer decoder; the hardware
tests check endpoints/alpha boundaries tightly and interpolated values with
explicit tolerances. Blend/depth state objects are cached as well.

An early main-park test save was backed up locally under
`logs/save-backups/main-park-20261017/UDATA-56550041` before reloading.
Its heavier views originally ran about 14-16 FPS. Native graphics reached
around 20 FPS with zero steady-state readbacks and roughly 0.8 host CPU cores.
Native BC uploads reduced measured texture preparation from about 13 ms to
under 1 ms per frame in this view. A further profile identified the original
vertical-blank wait as the remaining pacing problem. `GetTickCount64` deadlines
and a 10 ms worker timeout are replaced with an absolute 60 Hz QPC phase and
high-resolution host waitable-timer deadlines. Queued completion events still
wake the same worker immediately. Late callbacks coalesce missed interrupts
without shifting the phase or bursting interrupts into the guest.

That earlier main-park build held 30.0 FPS across repeated five-second samples,
including movement and changing views, with zero readbacks/frame and roughly 0.7-1.0 host
CPU cores. Delivered vblank frequency measures 60.00 Hz. The timer regression
checks ten minutes of phase at three host frequencies, fractional periods,
early/repeated polling, delayed callbacks and disabled-clock sleep behavior.
Menu rates exceeded 60 FPS in that run. Mystery Island's entrance, arrival
cutscene and movement inside the area were also verified at 30 FPS with the DSP boot fix
described below. Other areas still require gameplay validation.
Do not compare profiler/capture runs with ordinary frame-rate measurements.

## Widescreen and host resolution

The race rear-view pass shares its full-size color attachment with the main
view. Shorter viewports retain that attachment and its depth extent, and
partial clears use D3D11 ClearView without publishing the framebuffer to the
CPU. The car preview and race inset no longer force surface replacement and
readback every frame. The rear-view viewport is recovered from the authored
rectangle before the original widescreen clamp, then fitted to its HUD frame.

`nv2a_gpu_ps.c` caches native pixel shaders specialized to the combiner
instructions. Texture inputs and constant colors remain uniforms, so animated
factors reuse the same shader. Unsupported compilation falls back to the
universal shader; `RECOMP_GPU_PS=0` forces that diagnostic path. New programs
compile on first use. Hardware tests compare 256 one-to-eight-stage programs
against the CPU combiner, verify factor changes reuse the cache, and reject
silent compiler fallback. Both native and universal paths are tested.

The Windows display now supports live resize/maximize and Alt+Enter/F11
borderless fullscreen, including restoring the prior window placement.
Per-monitor DPI awareness uses physical client pixels. Presentation fits a
16:9 or optional 4:3 rectangle into the client area without vertical cropping.

Native GPU targets scale from 1x through 4x according to the fitted height;
1440p selects 3x. Guest surface sizes, addresses and pitches stay unchanged.
The title's horizontal AA can produce a 3840x1440 color target, which the GPU
samples into the 2560x1440 output. This is increased geometry resolution,
not an enlarged 480-line image. Scale changes publish dirty color/depth and
replace host attachments at completed-frame boundaries. Depth/stencil CPU
uploads replicate packed samples; CPU readback resolves to logical samples.
This automatic selection follows window size, not a frame-time controller.

Video flags use the XDK's actual EEPROM bit positions, and AV capabilities
agree with the widescreen setting. Guest HDTV modes remain disabled: the
host increases resolution independently of the original encoder mode.

`src/camera_bridge.c` enables Pure3D's existing aspect-compensated camera path,
updating projection and CPU culling together. Separate fixed-FOV menu and
orthographic/pixel UI cameras fit their authored bounds inside the view.
The fullscreen Select/Navigate/Back row and park minimap are visible.
Original transform input matrices are restored after the D3D call. Some
finite frontend background planes expose their edges at the wider camera
angle; their assets have not been extended.

An extended menu run also exhausted the guest contiguous allocator because
freed textures were retained. CTTR now enables the runtime's existing
`RECOMP_HEAP_RECLAIM` mode for launcher and direct EXE starts. The subsequent
menu-to-park load released 700 allocations and reused their addresses.
The allocator's reclaim regression passes. GPU tests cover actual 3x
subpixel geometry coverage, scaled blits/depth, exact clear baselines and
repeated 1x–4x transitions. The standalone `cttr_display_test` checks menu
bounds, world-camera isolation, pixel/orthographic fitting, original matrix
restoration and unchanged 4:3 behavior.

The final 1440p build measured repeated 30.0 FPS stationary samples and
29.6–30.1 FPS while changing park views, with zero steady-state readbacks.
Depth upload conversion now runs once per logical pixel before replication,
reducing preparation work in the tested changing views to 0.85–1.20 ms/frame.

## Controller polling

CTTR's verified XInputOpen/GetState/Close boundaries retain the original
device discovery and handles while polling the host controller directly for
state. The current bridge resolves guest-to-host mapping through
`xbox_OhciHostPadForGuestPort`; it does not assume a fixed first guest port.
Host slots 0-3 correspond to players 1-4 under the default topology. Each handle
tracks its own state, with mapping retained across reopen. Packet numbers change
only when the 18-byte gamepad state changes. Keyboard and diagnostic pad-file input use the
same serialized host report path. `RECOMP_NATIVE_INPUT=0` restores the original
USB-backed state reads for diagnosis; discovery and rumble still use USB.

To investigate a controller-related crash, launch with
`powershell -NoProfile -File ./play.ps1 -InputDiagnostics`. The report
callback drops oversized transfers and retains the previous input state.
On a fault it logs the transfer length and recent USB completions to
`logs/input-report-fault.log` and `logs/boot.stderr.log`. Direct EXE
launches can use `RECOMP_INPUT_DIAGNOSTICS=1` to collect that history
and `RECOMP_INPUT_FAULT_LOG` to select the fault log path.

This fixes a measured failure where the periodic USB queue stopped rearming
and all controls, including Pause, froze while the race continued. The ABI
test checks handle/port mapping, buttons, signed axes, packet transitions,
the exact 22-byte output, stack cleanup, close and fallback behavior.

## Audio assessment

Racing exposed frequent front-end service stalls even after rendering reached
30 FPS. The old interrupt gate delayed the APU whenever any host thread ran
at guest DISPATCH_LEVEL, then forced delivery after 50 retries. The APU now
respects its device level (5 in this runtime), so unrelated dispatch work
does not mask it. Equal or higher levels still defer delivery. A kernel test
covers nested levels, restoration and masks held by another host thread.

The original DirectSound IRQL-guard constructor/destructor (00280990/002809B2)
and ISR (0028441A) also share a recursive host critical section. This preserves
the driver's single-CPU exclusion around voice state while allowing prompt
audio interrupt service. Masking alone exposed an ISR voice-cleanup race;
both changes are required. A two-thread regression checks ISR exclusion,
nested guards and concurrent protected updates. The latest race has no new
starvation events after startup, and the user confirmed clean racing audio.

The Mystery Island loading stall exposed a missing DSP boot-ROM DMA. The
original DirectSound driver uploads GP/EP firmware through scratch memory and
reads EP program word 6 back at `FE85A018`. Previously program RAM remained
zero, so `DirectSoundDoWork` repeatedly reset the APU. The stalled run reached
69,646 resets and repeatedly starved audio. GP/EP reset release now copies the
actual 0x800-word firmware through the programmed scatter/gather pages, masks
words to 24 bits and publishes program RAM for CPU readback. DSP control pages
are trapped; data/program RAM remains directly mapped for bulk copies.

A clean launch of the corrected build loaded the supplied save, crossed into
Mystery Island, displayed its welcome banner and accepted movement at 30 FPS.
The DirectSound reset counter stayed zero. Completing the firmware transfer
inside the already-stalled process stopped resets but did not recover its
scene load; restart is required for that older process. Regression tests cover
both DSPs, non-contiguous scratch pages, firmware readback, reset edges,
24-bit masking and rejection of invalid sources without partial publication.
Existing APU interrupt and sequencer-pause tests also pass. GP/EP effects
remain passthrough; this implements firmware transfer, not DSP execution.

Audio device output already uses XAudio2 (`src/apu/apu_xaudio2.c`). Voice
commands, decoding/mixing and playback state still use the Xbox APU model.
GP/EP effects are stubbed/passthrough, not full DSP emulation. Existing
`src/audio/dsound_device.c` routes its buffer operations into the APU mixer;
it is not a complete native per-voice replacement. Current audio is retained
because the user confirmed good title-screen sound, and it is a small part
of the park CPU profile (roughly 4% of one core in the earlier profile).

Local read-only symbol evidence for this title/build came from an external
Cxbx-Reloaded symbol cache, `Crash Tag Team Racing-56d2c41b625e7558.ini`.
That cache and the local disassembly report are not distributed here.
Title ID 56550041 and XDK 5849 match; CDevice_KickOff=00254F90 corroborates
the address map against the already verified original GPU function.

Candidate native audio API boundaries from that cache (must verify bytes,
calling convention and live arguments before replacing them):

| API | Guest VA |
| --- | --- |
| DirectSoundCreate | 00282937 |
| IDirectSound_CreateSoundBuffer | 0028274D |
| IDirectSoundBuffer_SetBufferData | 00282183 |
| IDirectSoundBuffer_Play | 0028177F |
| IDirectSoundBuffer_Stop | 002817A3 |
| IDirectSoundBuffer_GetStatus | 002817BB |
| IDirectSoundBuffer_GetCurrentPosition | 002817D7 |
| IDirectSoundBuffer_SetCurrentPosition | 002817F7 |
| IDirectSoundBuffer_Lock | 00281813 |
| IDirectSoundBuffer_Unlock | 00280BF8 |
| IDirectSoundBuffer_Release | 00280BFD |
| IDirectSoundBuffer_SetFrequency | 00281C35 |
| IDirectSoundBuffer_SetVolume | 0028172B |
| DirectSoundDoWork | 00281843 |

Use a guest-handle-to-host-voice bridge with XAudio2 source voices, native
completion callbacks, exact PCM/Xbox ADPCM decoding and correct loop/seek/
status semantics. Preserve effects/mixbin behavior explicitly. Do not silently
replace the working audio path with the incomplete generic DirectSound layer.
No complete native per-voice audio renderer is implemented in this repository.
