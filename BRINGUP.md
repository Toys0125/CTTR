# Bring-up log

Historical observations from development builds, not a current setup guide.
Statements such as "current", "pending", and "no overrides" apply to their
individual entries. Later fixes supersede earlier failures and 30 FPS limits.
See [README.md](README.md) for setup, [MODERN_HOST.md](MODERN_HOST.md) for
current behavior, [PERFORMANCE.md](PERFORMANCE.md) for later measurements, and
[GAME_FILES.md](GAME_FILES.md) for original-file hashes.
Local logs, captures, analysis, reference projects, and save backups mentioned
below are not distributed. Recorded test counts are historical, not new checks.

## 2026-10-17: native host graphics and main-park performance

The updated main-park save is backed up in
`logs/save-backups/main-park-20261017/UDATA-56550041`. The previous heavier
views measured 14-16 FPS. The current build holds 30.0 FPS across repeated
five-second samples and movement, with zero steady-state framebuffer readbacks.
Menu rates exceed 60 FPS. Later areas await the user's next-save-point play test.

Graphics now uses native D3D11 vertex programs, unlit fixed-function transforms,
GPU-owned color surfaces, depth/stencil, clears, CopyRects, BC1/2/3 textures and
DXGI presentation. Texture storage and pipeline states are cached. Hardware
culling remains off to preserve geometry. A fixed-function program encoding
regression briefly collapsed the display into the top-left corner; its exact
perspective-divide failure is reproduced by a regression test and corrected.

The final park pacing limit was the coarse vertical-blank clock. Absolute
60 Hz QPC deadlines and a high-resolution host waitable timer replace the
millisecond clock/10 ms polling delay. Original ISR/DPC and guest waits still
determine completion. Delivered vblank frequency measures 60.00 Hz. Native
graphics is now the default in `play.ps1` and the executable. Compatibility
modes remain available explicitly. See `MODERN_HOST.md` for fallbacks and test
coverage. Four GPU configurations, four software/backend configurations and
the host-clock regression pass; the game build succeeds.

## 2026-10-16

Input: `<Xbox game directory>/default.xbe`.
The analysis copy has SHA-256
`5d3959120fbe079e12e0fdcb9afbaddcc9284af2a9102dd474bf6d6fa46c8578`.

- Parsed the retail version 2 XBE: title `0x56550041`, entry `0x0011D013`,
  29 sections, 136 kernel imports, XDK 5849.
- Full executable-section disassembly completed in 97.86 seconds after fixing
  eager Capstone decoding in callback CFG probes. Initial analysis spent more
  than five CPU minutes in CC-boundary probes before being stopped; that was
  not a completed baseline run, so no full-run speedup ratio is claimed.
- Disassembly found 20,930 functions and 1,022,114 instructions. 19,003 functions
  are in `.text`; the rest include XDK, Bink and other section entries.
- Function identification produced 25,156 heuristic classifications. These
  include inferred entries and are not used as extra disassembler seeds.
- ABI recovery produced 20,930 entries, including 4,242 detected as `thiscall`.
- Recompiler initialization repairs some function boundaries and reports
  20,998 functions before translation.
- C generation completed: all 20,998 functions translated, zero failures,
  1,756,674 lines, 84 chunks plus dispatch and unresolved-stub sources (about
  68 MB of C). One unresolved target remains: `0x00378820` in `BINKDATA`.
  Its generated stub consumes the return address and returns. The summary also records
  unimplemented instruction sites; successful translation does not establish
  correctness at those sites.
- All runtime libraries built with MSVC x64. The customized host compiles.
  Game compilation uses `/MP4` because MSBuild's project parallelism alone
  leaves the generated C in one compiler worker.
- Toolkit validation: 717 tests passed, one skipped, and 111 subtests passed
  in a Visual Studio developer environment. Running compile-based tests from
  a plain shell first failed because Clang could not find `libcmt.lib`; use
  `test-toolkit.ps1` to load the compiler environment.

## Changes made to the toolkit

- Getting started: explicit working directories and consistent extracted-file
  paths, exact analysis filename, full code-section selection, runtime-derived
  memory layout, 250-function chunk descriptions, and working-directory path
  semantics.
- Project template: resolve the guest entry VA through the generated dispatch
  table so naming changes cannot break the host's entry reference.
- CFG decoder: bounded lazy batches prevent each small callback probe from
  eagerly decoding the rest of a large section. Three regression tests cover
  bounded work, long instruction streams, and invalid-byte termination.

No game-specific function overrides or hardware bypasses have been added.

## First native boot (2026-10-17)

The `RelWithDebInfo` build succeeded with MSVC x64, producing
`build/RelWithDebInfo/crash_tag_team_racing.exe` (30,997,504 bytes) and its PDB.
The original XBE and the analysis copy were checked to have identical SHA-256.

The executable loaded all 29 XBE sections, resolved 136/136 kernel imports,
entered the recompiled guest at `0x0011D013`, created guest worker threads,
and reached file/save initialization. It then spun on indirect calls to
`0x00000000`. The 10-second watchdog ended the run with exit code 3, before
the host script's 30-second limit. No menu or gameplay has been validated.

Earlier in the boot, four measured ICALL targets were absent from dispatch:

- `0x002B1CFC` and `0x002B2703` in XPP
- `0x00251760` and `0x002525D0` in D3D

These were initially recorded in `analysis/runtime-seeds.json` (now tracked
as `runtime-seeds.json`). They had not yet been
applied to disassembly, and their relationship to the later null-call loop
has not been established. A missing `t:\$u\contentmeta.xbx` was also logged;
its absence alone does not establish the cause of the stall.

Original logs: `logs/first-boot.stdout.log`, `logs/first-boot.stderr.log`.
The latest reproduction uses `logs/boot.stdout.log`, `logs/boot.stderr.log`.
The watchdog samples the main guest thread; its stack dump omits stacks
outside the initial fixed stack bounds, so there is no recovered call chain
for this stall yet.

The next pass should incorporate only the four measured targets, regenerate,
and compare the resulting boot before introducing manual stubs. From the
toolkit directory:

```powershell
.venv\Scripts\python.exe -m tools.disasm ../crash-tag-team-racing/game_files/default.xbe --output ../crash-tag-team-racing/analysis/disasm --seed-functions ../crash-tag-team-racing/runtime-seeds.json -v
.venv\Scripts\python.exe ../crash-tag-team-racing/pipeline.py --from-stage identify
powershell -NoProfile -File ../crash-tag-team-racing/build.ps1
powershell -NoProfile -File ../crash-tag-team-racing/run.ps1 -Seconds 30
```

## Continued bring-up

The four first-boot runtime targets were recovered by seeded disassembly and
regeneration (21,000 translated functions after boundary repair). Guest USB
was activated by adding the missing `xbox_InputInit()`/`xbox_OhciInit()` calls
and enabling `RECOMP_USB`, framebuffer/pushbuffer execution, and APU support.
OHCI became operational and delivered guest interrupts. The next missing
target, `0x002B4125`, was measured, lifted from its reachable original CFG to
`0x002B4279`, and registered through the supplemental manual dispatch.
`supplement.py` keeps these measured entries separate from the primary
generation so a new target does not require recompiling every C chunk.

The reference project (external, not included) pins the same XBE hash. It supplies verified
startup/helper findings and an address-preserving analysis PE exporter, used
read-only by `inspect_original.py`. Its working boot XBE stubs game main;
it is not a complete playable implementation.

REA/Ghidra evidence for original function `0x00136660` is retained at
`analysis/rea/function_00136660.evidence.json`, Evidence ID
`ev_9e8cf89455f284f7951b74803a85a2a318b2fd33166dba28bda7b3618a75a929`.
It confirms the 162-byte queue routine and its virtual calls. The analysis
carrier is generated from this exact XBE with the reference exporter and
loses original headers/section permissions/loader semantics; source and
carrier digests and VA/file mappings are recorded alongside it.

First-null native backtraces and per-file ABI checks narrowed the corruption
to `0x0013D100` calling `0x002063EA`. The latter is an original XDK fiber
switch: it saves EBX/ESI/EDI/EBP/fs:[0] and guest ESP into the current fiber,
then restores another fiber's context and returns on its guest stack. The
generated C changes that guest state but keeps executing the previous
fiber's native call stack, causing the alternating stack/object corruption.
A project-local native fiber bridge now switches both stacks together. Its
standalone test covers repeated resumptions, native local continuity, guest
GPR/SEH state, x87/XMM state, negative TLS indices, and deletion. The real
game enters its fiber callback with the correct object pointer; the null
call loop is gone. No queue bypass or fake-success stub was introduced.

The next failure was a valid 256x256 indexed PNG rejected with "Invalid bit
depth in IHDR". Original bytes at 0x001BBC7A are F6 EA (IMUL DL), which must
write AX only. The lifter incorrectly wrote EDX:EAX, clearing EDX while it
held the bit depth. The toolkit now handles 8/16/32-bit one-operand MUL/IMUL
with correct destination widths and aliasing. Two regression tests cover
168,816 compiled cases and the exact instruction. All 719 toolkit tests
pass (1 skipped, 111 subtests). `audit_multiply.py` identified ten affected
primary functions; each has been refreshed with the corrected lifter.

A further measured XPP target, 0x002B36C0..0x002B3712, was recovered using
the supplemental CFG process. The game now decodes PNG data and submits GPU
commands. Its fence wait at 0x002552A7 stalled because the executor did not
know the title's semaphore address. `gpu_bridge.c` wraps original fence
emission at 0x002550B0 and binds MEM32(MEM32(0x0025E0B8)+0x30) to the executor.
Releases now advance completion in command order. This is not a submitted
counter mirror. A boot produced 529 draws and over ten million pixel writes
before reaching another wait. Menu and gameplay validation remain pending.

The next GPU wait compared a marker latch at 0xFD400B10 with the semaphore's
low fence bits. The executor updated this latch only under DMA walking, while
the default segment scanner already executed the releases. The toolkit now
handles the marker in both modes; backend regression tests verify parameter,
address/wrap, channel, and fence consistency (CTest 1/1 passed). Enabling
title-owned KEVENTs and vertical-blank delivery lets original D3D waits block
and wake correctly. The original copyright screen renders.

A measured Lua callback at 0x00124780..0x0012485C was recovered next. Startup
then opened all seven game archives and the Bink movies. The Bink converter
table remained null because CPU probe 0x0020CAB0 uses untranslated PUSHFD,
POPFD, and CPUID. `cpu_bridge.c` models that 110-byte probe for the Xbox's
Pentium III MMX capability, honoring the signed cache at 0x331388 and the
original 0x40000 disable flag. Its nine standalone cache/flag/ABI cases pass.
Decoding and conversion remain original translated code.

The initialized table exposed four additional converter entries, now lifted
and registered: 0x002AA720, 0x002AA7E0, 0x002AA970, and 0x002AABC0. The intro
movie plays in color at approximately 9-12 FPS in the software renderer, with
visible rendering artifacts. A further game callback at 0x0003C7D0 was then
recovered. Menu and gameplay checks are still pending; a native thread-stack
sampler (`cttr_sample`) and opt-in frame captures support the next probes.

## Menu, save, audio, and park bring-up (2026-10-17)

The original New Game path blocked on the miniport's software-method event.
`RECOMP_NV2A_IRQ=1` now models PMC/PGRAPH/PCRTC pending and enable registers,
write-one-to-clear acknowledgement, software trap data and FIFO re-enable.
The original guest ISR/DPC handles method 0x100 parameter 5 and signals the
miniport event; no synthetic game-event completion is used. Register and
protected-page MOV/RMW tests pass. New Game advances through Name Selection,
creates the port's own PLAYER save in previously empty slot 1, and reports
Save Successful. A later launch reports Load Successful and resumes it.

The park loads, plays its story movie, and reaches the original movement
tutorial and HUD. Its 3D scene was black. A complete captured frame contains
world draws followed by bloom/composite passes sampling an empty saved scene.
Original XDK CopyRects at 0x0024D360 emits NV062 surface methods on subchannel
3 and NV09F rectangle-copy methods on subchannel 2, which the executor was
discarding. The new SRCCOPY implementation is tested for 1/2/4-byte pixels,
unequal pitches, nonzero source/destination origins, padding preservation,
launch-on-SIZE, unsupported-operation rejection, and overlapping rectangles.
Runtime verification confirms the entrance, Crash, coins, and tutorial render.
Stick input moved Crash from the starting ramp to the gate and back. The
initial software-renderer baseline is approximately 3-5 FPS in that area;
this is functional bring-up, not yet playable performance.

Audio buffering is 2048 samples x 6 buffers. The user reported improvement
and good title-screen audio. A captured movie exposed repeated exact
256/512-sample silent blocks despite healthy source rings. The APU was
advancing its output while SECTL.XCNTMODE was OFF. It now preserves its
partial EP period and sample counter while stopped, still services IRQ/DSP
acknowledgement, and resumes when the sequencer restarts. A real frame-thread
stop/resume regression and the APU IRQ regression pass (2/2). A new 60-second
capture has no recurring 256/512-sample zero blocks; startup/transitions and
movie fades remain silent naturally. Over a subsequent 250-second run, host
starvation stayed at two spells instead of hundreds in the earlier run.

Movie block corruption was a separate lifter defect: MOVSX's 16-bit source
list omitted BP/SP. Original Bink IDCT instruction 0x002A747C (MOVSX EBP,BP)
therefore zero extended negative coefficients. The narrow correction passes
393,216 compiled signed-word cases and an isolated original-x86 versus C
comparison of 400 IDCT coefficient blocks. An executable-section audit found
four affected sites, all in primary functions 0x00166030 and 0x002A73D0; both
have been refreshed. Original decoding/conversion remains in use.

The measured one-stage MODULATE and texture-copy configurations have guarded
fast paths. They match the general interpreter bit for bit in 329,760 cases;
the general path remains the fallback. A helper benchmark improved 10-15x,
which is not a claim about whole-game frame rate.

Performance work now prioritizes the main menu, then the park, as requested.
The menu baseline is approximately 8-10 FPS. A read-only native stack sampler
(`cttr_sample --profile 10 30`) records per-thread CPU time, top/inclusive
symbols, and measured suspension overhead. Samples identify software raster
and texture filtering work, with the guest spending most of its time waiting
on GPU fences. Pixel counters now accumulate on worker-local stacks, texture
wrapping uses a power-of-two mask or one signed remainder (1,584,325 exact
equivalence cases), and transformed triangle batches distribute fixed absolute
rows among workers while preserving primitive/depth/blend order. Synthetic
pixel tests cover overlap, clipping lifetimes, allocation fallback, and both
single-threaded and parallel output. Whole-game menu measurement is pending.

A build without the temporary queue-chunk ABI checks did not respond to the
scripted controller in the title screen. The known baseline check is restored
for the next comparison; causality has not yet been established.

`play.ps1` launches without a watchdog or time limit, and closing the visible
framebuffer window exits its process. `run.ps1` remains the bounded diagnostic
launcher. Curated runtime callback seeds now live in tracked
`runtime-seeds.json`, outside ignored analysis. Original assets and the
reference repository are unchanged.
The executable also supplies the title's required runtime defaults so it can
be launched directly. Explicit environment settings still take precedence.

## Hardware rasterization and remaining frame artifacts

`play.ps1 -GpuRaster` enables an optional D3D11 bridge in the toolkit's
`nv2a_gpu_raster.c`. It explicitly selects the hardware adapter with the most
dedicated memory; this host logs NVIDIA GeForce RTX 4070. Original vertex
programs and clipping still run on the CPU. Transformed triangles, texture
sampling/filtering, depth, blending, alpha tests and register combiners run
on the GPU for supported batches. Cube-map/unsupported texture-stage modes
retain the software path.

Consecutive compatible draws stay on the GPU. CPU rasterization, clears,
CopyRects, fence releases, software-method notifications, target changes and
presentation synchronize pending color/depth memory. Texture uploads are
cached by metadata and a hash of every source byte, including updates to
textures at reused addresses. The general GPU combiner passes 256 comparisons
with the C evaluator (one to eight stages, four textures, mapping, mux, dot
products and final combiners), with an allowed one-byte color difference.
Hardware regressions also cover depth ordering, alpha, masks, projective and
bilinear sampling, negative wrapping, target switches and render-target reads.
The four software raster regression configurations continue to pass.

The title/main-menu flow measured 23-25 FPS with full GPU combiners and the
original busy command poller; replacing its idle Sleep(0) with a high-resolution
100-us wait reduced total process usage to roughly one host core, with the
menu around 20-21 FPS. The two original XDK flush loops also yield through a
high-resolution timer instead of consuming a core. Their original MMIO
completion conditions remain authoritative. `RECOMP_GPU_POLL_YIELD=0` restores
the original guest polling behavior for comparison. `[GPU PERF]` reports
five-second frame rate, process CPU time in core equivalents, hardware draw
count and readbacks per frame.

The user reported stutter, black flashes and one-frame geometry errors. A
300-frame flip-synchronized menu capture found isolated missing text and a
changed navigation icon, with no fully black captured frame. The framebuffer
publisher/consumer now lock buffer reuse to prevent a preempted window copy
from observing two different frames. The normal launcher had selected the
older segment scanner, which drops incomplete method packets and infers ring
wrap bounds. It now selects the original DMA walker (`RECOMP_PB_WALK=dma`),
whose pending-packet and jump behavior is regression-tested. In-game capture
comparison with that walker produced 300 bit-identical complete frames in the
same static menu. The missing text and changed icon from the segment-scanner
capture did not recur. A fully black frame has not been reproduced in either
capture; checking the displayed image and transitions remains necessary.

A subsequent optimization keeps the software model's depth surface on the
GPU across changes of color target. Color-only CPU consumers publish color
without forcing depth readback; software depth access/fence waits still
synchronize it. A complete clear can discard the matching old depth surface.
Actual-GPU tests cover retained occlusion across target/color boundaries,
explicit publication, and clearing the matching versus another depth surface.
The initial in-game comparison regressed menu performance: loading the full
depth surface for small postprocess targets costs more than the saved copies.
This experiment is now gated by `RECOMP_GPU_DEPTH_RESIDENT=1` and disabled by
default; both normal and experimental hardware test configurations pass.

The first hardware park measurement was about 6 FPS with roughly 280 hardware
batches and 25 readbacks per frame. An eight-second native profile attributes
most executor waiting to the GPU/driver, with remaining software work around
the shadow passes. The next build adds D24S8 hardware stencil, cached stencil
state across software synchronization, explicit stencil clear, and original
front/back winding/culling. Actual-GPU tests cover mask/clear, wrapping
increment, depth-fail operations, and culling. Visibility queries now use
deferred D3D11 occlusion queries rather than falling back to CPU rasterization;
reports accumulate GPU and CPU counts, preserve repeated reads, and reset on
the original CLEAR_REPORT_VALUE method. Tests include occluded counts and
query-queue rollover.

Linear ARGB/XRGB textures now decode with exact row copies, avoiding repeated
format/address work for every postprocess texel; pitch, padding, channel and
alpha tests pass. `[GPU COST]` adds per-frame CPU timing for texture preparation,
depth/state preparation, submission, readback waiting and copying. The new
shadow/query/linear-decode build is running; its park comparison is pending.

For a bounded presentation capture, launch with `-CaptureFrames` and create
`logs/flicker/frame.flag` when the desired screen is visible. Up to 300 exact
published frames and a brightness/hash CSV are recorded. `-CapturePrefix`
selects another prefix for comparisons. `analyze_present.py` identifies
isolated frame changes and produces a contact sheet (optional Pillow/NumPy
analysis dependencies in the toolkit venv). Captures remain ignored local data.

## Mystery Island transition (2026-10-17)

The user reported an endless loading screen when entering Mystery Island.
Live stacks found `DirectSoundDoWork` calling the APU reset path repeatedly:
guest counter `0029C048` reached `0001100E`. The driver's firmware check at
`FE85A018` returned zero despite the actual EP scratch image containing
`00CCCCCC` at program word 6. The host had never performed the DSP boot-ROM
scratch-to-program DMA on reset release.

Implemented that hardware transfer for GP and EP in the shared APU runtime.
Both scatter/gather source pages are validated before publication. The real
firmware words are masked to 24 bits and copied to internal and mapped PRAM.
Only the DSP control pages join the existing MMIO trap; ordinary DSP memory
still supports the driver's bulk reads/writes. No guest firmware signature or
scene completion flag is fabricated.

The already-stalled process stopped resetting after completing the missing
transfer, but remained on its loading screen. A clean launch of the corrected
executable loaded the main-park save, crossed the entrance, rendered the
Mystery Island arrival cutscene and welcome banner, and accepted movement
inside the area. Scene measurements held 30 FPS with zero steady-state GPU
readbacks; the DirectSound reset counter remained zero. Save backup:
`logs/save-backups/area-stall-20261017-161258`. Prior failure logs:
`logs/mystery-island-stall-before-dsp-fix.*.log`.

Validation: `apu_dsp_boot_test`, `apu_irq_test` and
`apu_sequencer_pause_test` pass. The game executable and matching symbols were
rebuilt successfully. The next-save-point playthrough remains a user test.

## Widescreen, resize and 1440p (2026-10-17)

Implemented DPI-aware resize/maximize and Alt+Enter/F11 borderless fullscreen.
The default 16:9 view fits the window without cropping, and native GPU target
resolution follows the view height (1x–4x, 3x at 2560x1440). Fixed scales and
4:3 are available through `play.ps1 -RenderScale N -StandardAspect`.

The original camera held horizontal FOV fixed, cropping top/bottom in wide
mode. A Pure3D wrapper enables its built-in aspect compensation so projection
and CPU culling agree. The separate fixed-FOV frontend camera also needed
compensation: its Select/Navigate/Back prompts now remain fully visible.
Pixel/orthographic canvases retain their authored bounds. Widened frontend
background planes still expose some authored edges.

Live checks covered 960x540 window restoration, maximize, 2560x1440 fullscreen,
save loading and park movement with a visible minimap/coin counter. The latest
build records repeated 30.0 FPS stationary park samples with zero readbacks;
changing views initially measured 27–30 FPS before optimizing depth uploads
to convert each logical sample only once. After that optimization, changing
views measured 29.6, 29.9 and 30.1 FPS with 0.85–1.20 ms of preparation per
frame and zero readbacks. Guest allocations are now reclaimed
for streaming scene/menu textures; a prior extended menu run exhausted the
64 MB arena when reclamation was disabled. No allocator expansion was needed.

Validation: four GPU configurations, the standalone camera/UI boundary test,
and the existing heap/contiguous reclamation regression pass. GPU coverage
includes real increased-resolution triangle edges, scaled depth/blits,
depth-clear sentinel preservation and repeated scale transitions. Logs are
archived locally under `logs/display-validation/`.

## Racing mirror, rendering cost and controller polling (2026-10-17)

Reproduced on Pirates of the Carburetor after the countdown at 2560x1440
fullscreen, automatic 3x GPU resolution. The mirror's original widescreen
viewport was clamped before SetWindow, discarding its top. The camera bridge
now recovers the authored rectangle and fits it to the visible HUD frame.
The complete rear-view image fills that frame in the corrected build.

Inset passes also changed the apparent height of a shared color surface.
Keeping the full attachment and matching depth extent, plus GPU rectangular
clears, removes the repeated surface readbacks. The car preview improved
from roughly 12.5 FPS with four readbacks per frame to over 90 FPS.

Race rendering still saturated the RTX 4070 with the universal per-pixel
combiner interpreter. Cached native pixel shaders now specialize the verified
combiner instructions while retaining colors/textures as uniforms. The latest
race samples hold 29.9-30.0 FPS with the mirror active, zero readbacks/frame
and approximately 0.75-0.91 host CPU cores. A GPU sample measured 46% utilization
and 13% memory utilization, compared with the earlier 100%/96% sample. These
are observations of this track and host, not a guarantee for every race.

The control freeze was separate: the periodic USB queue stopped rearming
while gameplay continued. Native XInputGetState polling now uses the original
gamepad handles and a stable guest-to-host port map. Discovery and rumble
retain their original USB paths. The shared host-report reader is serialized
across the USB worker and native polling. A missing verified x87 helper at
001FA3F4 is also retained in runtime seeds, correcting its stack pop and
eliminating repeated unresolved-call logs.

Validation: all four actual-GPU configurations pass. The native shader tests
compare 256 programs with CPU output, require successful native compilation,
and check cache reuse when constant colors change. The camera test covers
recovery from a preclamped mirror rectangle. The input ABI test covers exact
state writes, packet edges, signed axes, close/reopen, multiple guest ports
and diagnostic fallback. Executable and matching symbols are rebuilt.

The user then confirmed frequent race audio dropouts. Service measurements
found thousands of APU interrupt hold-offs per five-second interval because
the mask treated unrelated DISPATCH_LEVEL work as blocking a hardware IRQ.
The runtime now tracks masks by level and delivers the APU at device level 5.
CTTR's original audio guard constructor/destructor and ISR share a recursive
host critical section, preserving exclusion for voice cleanup across host
threads. Removing the broad mask without that exclusion exposed a cleanup
race; the final implementation includes both corrections.

The kernel mask regression checks dispatch preemption, nested/equal/higher
levels, restoration and cross-thread masks. The project synchronization test
checks ISR exclusion, recursive guards and concurrent voice-state updates.
Both pass, along with existing APU interrupt, sequencer-pause and DSP boot
tests. In the latest race, starvation/underrun counters remain at their startup
baseline and the user reports clean audio. Pause and resume are verified
while racing, with performance remaining about 30 FPS.
The extended final run covered all three laps and returned to the driving
menu without a crash or additional audio starvation. Runtime evidence and
the bounded audio recording are under `logs/race-validation/`.
