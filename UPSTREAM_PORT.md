# CTTR port to upstream xboxrecomp v0.18.0

The game builds against the prepared `.toolkit/xboxrecomp/` integration checkout.
The `xboxrecomp/` submodule pins the public upstream v0.18.0 baseline
so standard recursive clones work. The integration starts at upstream v0.18.0
(`37b61d589168adee3680fabd51805ee81427bf07`) and merges the saved CTTR runtime
(`c7b39a8`). It retains the CPU combiner implementation from `ba736be`.
The validated toolkit integration commit, recovered from checked-in patches, is
`c1033d458cda08749b3c96d5965e150c5da9ea0f`.

The local native D3D11 renderer, direct GPU presentation, texture/geometry
caches, surface coherence, DSP boot support and game integration hooks are
ported onto the newer runtime. Upstream's recompiler implementations,
guest CPU scheduler, interrupt safe points, timer scheduling, swizzled-surface
support, vertex colour saturation and decoding cache remain in use.
The existing generated code and the user's original Xbox assets were used for
the build; original assets and generated sources are not committed.

## Integration fixes

- Map the game's suspend/resume hooks to upstream's guest CPU scheduler.
- Route GPU software-method dispatch through the upstream timer/DPC thread,
  under its interrupt gate, and use the existing timer wake mechanism.
- Raise vblank through the GPU MMIO model API when register pages are protected.
  The plain-memory vblank acknowledgement watcher remains for unmodeled MMIO.
  A protected-page regression covers enabled and masked delivery and guest W1C.
- Preserve the complete queued triangle setup before software interpolants.
  Retain upstream clipping/filter gradients and decoded shader invalidation.
- Preserve stopped-sequencer DSP periods when no independent software mixer or
  test tone requires output.
- Preserve controller-port mapping and GPU flush wakeups used by the game.
- Select upstream's absolute 60 Hz vblank mode with `RECOMP_VBLANK=paced`.

## Validation

Windows x64 MSVC 19.51, `RelWithDebInfo`, using the validated integration runtime.
Targeted CMake/CTest suites cover combiners, vertex shaders, native indices,
texture addressing, host clock, GPU interrupts, APU interrupts/DSP boot/pause,
hardware rasterization, software backend pixels, interrupt progress and safe
points. The backend suite includes single-thread, four-thread, queue-allocation
failure and unbatched cases. Logs are local under `build/upstream-validation/`.
Non-Windows builds have not been validated for this integration.
All 27 targeted runtime CTests and four game-side regression executables pass.
Eight additional recompiler regressions pass, covering bounded CFG probes,
MOVSX BP/SP and compiled multiply width/alias behavior. The uncached CFG path
retains bounded decoding alongside upstream's decoded-instruction cache.

The live 4:3 smoke test covers startup movies, title and saved-game menus, park
entry and native GPU rendering. A scripted analog movement input was also
visually verified in the park. It uses 640 x 480 internal rendering in a
1280 x 960 window, VSync off, uncapped. Audio output was muted during the smoke
test; this does not establish listening quality or full-game compatibility.
These smoke samples are not replacements for the earlier controlled performance
comparison in `PERFORMANCE.md`.

### Conversation follow-up (2026-11-21)

Widescreen character-interaction mattes now extend across the full frame.
The bridge widens only the original `LetterboxPresentationElement` pixel
vertices while drawing; the HUD safe area, matte animation and 4:3 coordinates
remain intact. The display regression checks the actual HUD projection, repeated
draws, restored vertex bits, animation writes and the guest stack convention.
Coco's live conversation was also captured with both bars spanning the frame.

Repeated EP control writes previously reset the host PCM assembly cursor.
Live taps showed a rendered 32-sample slice being overwritten when the cursor
repeated zero, creating sharp discontinuities between submitted periods.
The cursor now stays independent of DSP firmware resets. The DSP boot test
failed before this fix and passes afterward, including repeated writes at all
24 tested cursor values, firmware reset transitions and partial-buffer retention.
The monitor suite additionally verifies complete, ordered sample delivery with
EP writes during every slice; its stopped-sequencer expectations now reflect
the integration's existing hold behavior when no host mixer needs output.

All four APU IRQ/boot/pause tests, three monitor variants, the display test and
the game audio synchronization test pass. A final widescreen live run used a
copied save and captured Coco's dialogue. In two 12-second dialogue windows,
abnormal 256-sample-boundary jumps fell from 35 to zero (jump > 1,000 PCM units
and > 8 times the mean neighboring differences). This is a focused discontinuity
check, not a perceptual audio-quality score or a performance comparison.
Master output was muted during capture; the PCM tap precedes master volume.
Raw recordings/logs stay local under `build/performance/combiner-live/`.

## Build and launch

The integration commits remain local pending upstream publication. The four
Git patches and original commit metadata in `patches/xboxrecomp/` recover the
exact validated commit from public upstream history, including the original merge
parents. The setup helper verifies each tree and commit hash using a temporary
index before switching the prepared toolkit checkout. The public baseline
submodule remains clean; the patched runtime lives in ignored
`.toolkit/xboxrecomp/`. Existing tracked edits are preserved.

```powershell
git submodule update --init --recursive
python tools/setup_toolkit.py
python -m venv .toolkit/xboxrecomp/.venv
./.toolkit/xboxrecomp/.venv/Scripts/python.exe -m pip install capstone==5.0.9 pytest
cmake -S . -B build -G 'Visual Studio 18 2026' -A x64 "-DXBOXRECOMP_DIR=$PWD/.toolkit/xboxrecomp"
cmake --build build --config RelWithDebInfo --parallel 4 --target crash_tag_team_racing
powershell -File ./play.ps1 -StandardAspect -RenderScale 1 -WindowWidth 1280 -WindowHeight 960
```

The packaged executable still uses the original asset paths configured in
`src/main.c`. It is a local development build, not a portable game distribution.
Its manifest records both Git commits and executable SHA-256.
