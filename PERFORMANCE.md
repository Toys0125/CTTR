# Recorded performance

These are historical measurements on a particular machine and toolkit build,
not fresh benchmarks or guaranteed frame rates. Raw evidence under `build/`
is ignored and is not included in a checkout. The measurements used additional
local toolkit modifications now retained in the CTTR integration pin; see
[README.md](README.md) for setup using the checked-in Git patches. The current default cap is Unlimited; the 165 FPS
cap below was selected for those runs.

## Main park

The final 65-second park bridge benchmark averaged **155.78 presented FPS**.
The GPU's five-second intervals had a median of **155.7 FPS** and a minimum of
**147.1 FPS**, at approximately 720 hardware batches per frame with no readbacks.

Hardware: Ryzen 7 9800X3D, RTX 4070. Settings remained 2560×1440 windowed,
widescreen enabled, render scale 2 (960 internal vertical pixels), VSync off,
and the existing 165 FPS cap. Resolution, draw distance, shader arithmetic,
textures, geometry, and effects were retained.

## Measurements and limits

| Run | Duration | Presented FPS average | Lowest five-second interval |
| --- | ---: | ---: | ---: |
| Final Tomb Town / Fairy bridge view | 65 seconds | 155.78 | 147.1 |
| Earlier bridge view, same final build | 65 seconds | 144.46 | 115.3 |
| Four camera input trials | 12 seconds each | 154.08–158.08 | Not collected |

The final heavy-view run exceeded the 120 FPS target throughout its measured
five-second intervals. The earlier pass did contain a dip below 120; these
measurements do not promise a minimum for every frame, loading sequence, or
every location in the park. Benchmarks exclude initial shader compilation.
No other GPU regression tests ran during these measurements.

Raw evidence is in `build/performance/benchmark-sustained.json`,
`benchmark-sustained-first-view.json`, `park-angle-validation.json`, and
`phase5.stderr.log`. Actual presentation counters over host timestamps are
used; the TAS status's legacy FPS field ignores zero-millisecond intervals
and underreports high frame rates.

## Implementation

- Cache decoded vertex attributes and triangle indices after comparing every
  relevant source byte and the complete stream/index key. Hash collisions
  select candidates only; they never authorize reuse. Overlapping interleaved
  streams are checked once. The cache has 4,096 entries and a 96 MiB limit.
- Recheck fixed-function vertices against the current transformation matrix.
  Shader constants, textures, viewport, and render state remain live per draw.
- Promote repeatedly validated geometry to immutable GPU vertex/index buffers.
  Generation identities prevent stale reuse after mutations or eviction.
  The GPU geometry cache is bounded to 128 MiB; allocation failures retain
  the streaming path.
- Validate cached textures with exact byte comparisons and a fast candidate
  lookup, replacing repeated whole-image scalar hashes and table scans.
  CPU snapshots and GPU texture storage share a 256 MiB cache budget.
- Represent a uniform depth-clear baseline with one value rather than
  rewriting the scaled snapshot. CPU depth values and stencil preservation
  retain their original behavior.
- Cache startup debug environment settings outside mesh loops, and collect
  per-command survey counts only when `RECOMP_PB_SCAN` is enabled.

The renderer changes are in the development toolkit's `src/kernel` sources;
the projection debug-setting change is in `src/camera_bridge.c`.

## Validation

The paused final scene was captured with geometry caches disabled (diagnostic
mode 64) and with production rendering (mode 0). **Zero pixels differed outside
the rotating pause-menu gear.** See `build/performance/quality-final.json`,
`quality-reference.png`, and `quality-optimized.png`.

Passed checks:

- Actual GPU rendering: all four configurations, including native surface
  coherence and resident depth. Tests compare resident/streaming geometry,
  cache generation replacement, changed shader constants, depth-clear
  sentinel preservation, stencil behavior, and texture mutations.
- Geometry cache: exact invalidation, key collisions, eviction, aligned data,
  and generation identities; native index topology and winding tests.
- Pushbuffer walk regression.
- Display/HUD, park menu capacity, PC menu/controller navigation, and frame
  pacing regression executables.
- `git diff --check` in the toolkit repository.

To repeat a stationary benchmark, create `build/performance` and launch with
the following environment in the same PowerShell session. `play.ps1` redirects
stderr to `logs/boot.stderr.log`; the benchmark expects its session-specific
log, so redirect the executable directly for this diagnostic run:

```powershell
New-Item -ItemType Directory -Force build/performance | Out-Null
Set-Content build/performance/mode.txt '0'
$env:RECOMP_RENDER_DIAG = "$PWD/build/performance/mode.txt"
$env:RECOMP_TAS_STATUS = "$PWD/build/performance/phase5-status.json"
$env:RECOMP_TAS_CMDS = "$PWD/build/performance/commands.txt"
$env:RECOMP_FRAME_RATE_LIMIT = '165'
$env:RECOMP_VSYNC = '0'
& ./build/RelWithDebInfo/crash_tag_team_racing.exe 2> build/performance/phase5.stderr.log
```

Keep the game running in a stationary scene and run the benchmark in a second
PowerShell session from this project directory. Match the recorded resolution,
aspect, and render scale through PC Settings before comparing results:

```powershell
python tools/benchmark_renderer.py --session phase5 --sustain 65
```

`--geometry` compares decoded caching disabled (64), streaming GPU buffers
(128), and production (0), without moving the camera. The tool restores mode 0.

## Four-player split screen

Tiki Turbo was tested through the regular multiplayer menu with four simulated
controllers, at the same resolution, render scale, and frame-rate settings as
the park tests. Each comparison alternated reference and optimized modes twice
within one session. FPS comes from presented frames over host time. The frame
time column averages the median five-second-window p95 from each run.

| Scene | Reference FPS | Optimized FPS | Reference p95 | Optimized p95 |
| --- | ---: | ---: | ---: | ---: |
| Starting grid | 89.05 | 108.95 | 14.50 ms | 11.35 ms |
| Stationary after driving, with concurrent desktop load | 73.93 | 84.62 | 17.53 ms | 15.22 ms |
| Final starting grid, changing packed-index decoding only | 114.13 | 120.93 | 10.85 ms | 9.78 ms |

The final 25-second simultaneous throttle test averaged 110.48 FPS. An earlier
18-second run under concurrent desktop load averaged 82.12 FPS. The final paused
comparison found no changed world or HUD pixels in any quadrant. All image
differences were inside the animated pause gear. One extended grid run stalled in
the guest audio callback list. A later session completed the driving test and both
comparisons without the stall. Its cause remains unconfirmed.

The renderer skips byte-identical shader constant uploads and redundant pipeline
bindings, transforms repeated fixed-function indices once per draw, and decodes
directly into packed vertex buffers. Geometry streams that repeatedly change
before reuse temporarily bypass the cache. The cache continues to validate all
source bytes on reuse. The camera bridge resolves the restart-only wide-screen
setting and HUD widget IDs at startup. The DMA walker decodes packed index runs
together while respecting the current submission boundary and index capacity.

Raw results are in `build/performance/split3-measure.json`,
`split5-measure.json`, `split5-drive.json`, `split5-quality.json`, and
`split7-measure.json`, `split7-drive.json`, and `split7-quality.json`.
Diagnostic mode bits are 256 for forced constant uploads, 512 for per-index
fixed-function transforms, 1024 for forced pipeline binds, 2048 for the
two-step vertex packing path, 4096 for always caching changing geometry, and
8192 for scalar packed-index dispatch. Production uses mode 0.

### 150 FPS target

Four-controller runs through the Tiki Turbo race use the saved 2560×1440
widescreen settings, 2× render scale, VSync off, and a 165 FPS cap. The
simulated controllers each apply throttle. A starting-grid sample, a
40-second run, and a later restart can have different draw counts and
frame times.

The renderer now keeps native triangle strips intact, narrows color-target
lookups to live resources, and retains matching texture and output bindings.
The DMA walker copies submitted inline vertices in bulk and acknowledges
pending flushes during a walk. Software interpolation inputs are prepared
only when the software rasterizer needs them. Full source comparisons still
govern cache hits.

Native CTTR launches use `RECOMP_GPU_COALESCE_WAKES=1`,
`RECOMP_GPU_SPIN_US=200`, and `CTTR_GPU_PUSH_BUFFER_FACTOR=4` by default.
The larger buffer changes the guest DMA ring from 512 KiB to 2 MiB and
the submission interval from 32 KiB to 128 KiB. A failed allocation retries
with the original sizes. The spin can use additional host CPU time.

The binding experiment averaged **148.5 FPS over 40 seconds** and reached
150 FPS in 21 of its 40 one-second samples. The paused comparison matched
all four views except for the animated gear. See
`build/performance/split150bind-drive.json` and the corresponding frames
`split150bind-00003.bmp` and `split150bind-00004.bmp`.

The test with transformed-vertex reuse averaged **150.5 FPS** over 40
seconds, with 25 one-second samples at or above 150 FPS and
a one-second low of 125 FPS. The matched captures again differed only in the
animated gear. The raw samples and captures are
`build/performance/split150reuse-drive.json`,
`split150reuse-00003.bmp`, and `split150reuse-00004.bmp`.

Shaders with a small set of statically addressed constants use a 432-byte
buffer. Programs with dynamically addressed constants or a larger set use
the full 3,120-byte buffer. The standard launch with these changes averaged
**151.6 FPS** over 40 seconds at the same graphics settings. The slowest
one-second sample was 119 FPS. The four viewport images matched the
reference pixel for pixel. Source data is in
`build/performance/split150compact-drive.json`,
`split150compact-00003.bmp`, and `split150compact-00004.bmp`.
A repeat on the same build averaged **145.7 FPS** over 40 seconds, with
the largest frame-rate drops near the end of the sample.

The next build reused triangle setup and evaluated each fixed-function
light's RGB contributions together, with the same floating-point
operations. Its first standard-launch run averaged **155.5 FPS** over
40 seconds, with a low of 119 FPS. The paused comparison switched to
scalar lighting and the reference rendering paths. All differences were
inside the animated pause gear. See `build/performance/split150light-drive.json`
and `build/performance/split150light-quality.json`.

A second standard launch of that build averaged **153.3 FPS** over
40 seconds and dropped to 127 FPS in its slowest one-second sample.
The two runs averaged **154.4 FPS** together. See
`build/performance/split150final-drive.json`.


## Live CPU combiner comparison (November 21, 2026)

The `perf/nv2a-cpu-combiners` evaluator change was tested in the actual game,
standing still at the park entrance facing Tyrannosaurus Wrecks. In this paired
sample, software-renderer FPS rose from **6.39 to 8.31**
(**30.0%**), and mean frame time fell by
**23.1%**. This is an end-to-end live-game measurement,
separate from the evaluator microbenchmarks.

| Renderer | Reference FPS | Optimized FPS | Reference mean frame time | Optimized mean frame time | Timed duration per variant |
| --- | ---: | ---: | ---: | ---: | ---: |
| CPU software | 6.39 | 8.31 | 156.44 ms | 120.32 ms | approximately 40 seconds |
| Native GPU | 319.71 | 328.77 | 3.13 ms | 3.04 ms | 35 seconds |

Both variants used **4:3**, a **1280 x 960** window, native **640 x 480** internal
rendering (scale 1), VSync off, and no frame cap. Hardware was a Ryzen 7 9800X3D
and RTX 4070 on Windows 11. Audio hardware continued to run with output muted.
Each launch used its own copy of the same save. Captures confirmed the same
park viewpoint; a 15-second warmup after scene navigation preceded each sample.
FPS is completed frame flips divided by elapsed host time from TAS status
counters, not the status file's legacy `fps` field. Mean frame time is the
reciprocal of that measured FPS.

The two x64 MSVC 19.51.36263 `RelWithDebInfo` executables shared all game and
runtime sources and flags (`/O2 /Ob1 /Zi /MD`). Only
`src/kernel/nv2a_combiner.c` changed: reference from upstream `37b61d5`, optimized
from `ba736be`. The rest of the runtime came from the saved local `c7b39a8`
snapshot, which supplies the interfaces needed by this game. This isolates the
evaluator change in the live title; it does not compare two complete upstream
runtime versions.

**Limits:** each renderer has one optimized run followed by one reference run.
These are preliminary paired measurements, without counterbalanced repeats or
a confidence interval. NPCs and animations continued to run, and draw counts
varied slightly. The GPU pair's 2.8% FPS difference does not
establish a GPU-path benefit: this change targets software pixel evaluation.
The software renderer's existing visual differences from the GPU renderer are
also outside the scope of this change. No pixel-perfect cross-run image claim
is made. The existing p95 logger only covers the GPU path; its median
five-second-window p95 was 4.118 ms reference and 3.965 ms optimized.

The reviewable raw counters, executable hashes, settings, revisions, and
per-run results are in
[benchmarks/nv2a-combiner-live-2026-11-21.json](benchmarks/nv2a-combiner-live-2026-11-21.json).
Full local logs, copied saves, and before/after BMP captures are under
`build/performance/combiner-live/<session>/` (ignored by Git). The first two
menu-navigation attempts are excluded; no loading or menu sample is used above.

The driver is [tools/benchmark_combiner_live.py](tools/benchmark_combiner_live.py).
After building the matched executables, repeat the GPU run with:

```powershell
python tools/benchmark_combiner_live.py --exe build/RelWithDebInfo/crash_tag_team_racing.combiner-fast.exe --session native-fast-repeat
```

For software rendering, add `--software --manual-route --seconds 40`. The driver
waits for `scene-ready.flag` in its session directory. Use the game's existing
`pads.txt` input protocol (`p1-a:180`, `p1-start:180`, `p1-right:180`) and `cmds.txt`
capture command (`shot`) to navigate and verify the park. Create the flag after
confirming the viewpoint. Repeat with `crash_tag_team_racing.combiner-baseline.exe`
and a fresh session name. The driver applies the same 4:3 settings for both.
