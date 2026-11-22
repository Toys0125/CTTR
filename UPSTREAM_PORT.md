# CTTR port to upstream xboxrecomp v0.18.0

The game now builds against its pinned `xboxrecomp/` submodule on
`cttr/upstream-integration`. The integration starts at upstream v0.18.0
(`37b61d589168adee3680fabd51805ee81427bf07`) and merges the saved CTTR runtime
(`c7b39a8`). It retains the CPU combiner implementation from `ba736be`.
The pinned toolkit integration commit is
`dcf376cc49c4dd6281dba42853c654168ad2478d`.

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

Windows x64 MSVC 19.51, `RelWithDebInfo`, using CMake's pinned submodule path.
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

## Build and launch

The integration commits are local until explicitly published. The build package
includes a toolkit Git bundle so the submodule commit can be recovered without
an upstream publication. For an already initialized submodule:

```powershell
git -C xboxrecomp fetch <path-to-xboxrecomp-integration.bundle> cttr/upstream-integration
git -C xboxrecomp checkout FETCH_HEAD
cmake -S . -B build -G 'Visual Studio 18 2026' -A x64 "-DXBOXRECOMP_DIR=$PWD/xboxrecomp"
cmake --build build --config RelWithDebInfo --parallel 4 --target crash_tag_team_racing
powershell -File ./play.ps1 -StandardAspect -RenderScale 1 -WindowWidth 1280 -WindowHeight 960
```

The packaged executable still uses the original asset paths configured in
`src/main.c`. It is a local development build, not a portable game distribution.
Its manifest records both Git commits and executable SHA-256.
