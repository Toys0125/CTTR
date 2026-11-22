# Crash Tag Team Racing recompilation

Local bring-up project using the pinned upstream-based `xboxrecomp/` submodule.
See [UPSTREAM_PORT.md](UPSTREAM_PORT.md) for the v0.18.0 integration, validation and build.
 This is a
port under active bring-up. Startup movies, title/menu input, save creation,
save loading, and the park's 3D scene and tutorial/HUD run. Park movement has
been verified. Use `play.ps1 -NativeGraphics` for the current D3D11/DXGI path:
native vertex programs, unlit fixed-function transforms, GPU-owned render
surfaces and compressed textures. Menu performance is over 60 FPS; the updated
main-park save now holds 30 FPS after correcting host vertical-blank timing.
The transition into Mystery Island, its arrival cutscene and movement inside
the area are verified at 30 FPS after fixing DSP firmware boot DMA.
Pirates of the Carburetor now runs around 30 FPS at 1440p fullscreen with
the complete rear-view mirror visible. Native controller polling fixes the
observed all-controls freeze. Audio interrupt masking and driver synchronization
remove the frequent racing dropouts; the user confirmed clean racing audio.
Native graphics is the default for normal launcher and direct EXE launches.
The older software and GPU compatibility modes remain available for diagnosis.
See `MODERN_HOST.md` for implementation details and current limits.

The original assets remain at:
`G:\Games\CxbxReloaded\Games\Crash Tag Team Racing (USA)`.
`src/main.c` uses that absolute directory for the XBE and game data. A local
copy of just `default.xbe` in `game_files/` is used for offline analysis.
Both copies must match when regenerating code.

## Commands

Run from this directory in PowerShell:

```powershell
# Analysis through C generation; per-stage logs are written to logs/.
rtk proxy xboxrecomp\.venv\Scripts\python.exe .\pipeline.py

# Resume generation after a completed analysis:
rtk proxy xboxrecomp\.venv\Scripts\python.exe .\pipeline.py --from-stage recomp

# Configure and build the executable with symbols.
rtk proxy powershell -NoProfile -File .\build.ps1

# Launch without a timeout or watchdog.
rtk proxy powershell -NoProfile -File .\play.ps1 -NativeGraphics

# Borderless fullscreen with automatic GPU resolution scaling.
rtk proxy powershell -NoProfile -File .\play.ps1 -Fullscreen

# Test hardware rasterization; vertex execution remains on the CPU.
rtk proxy powershell -NoProfile -File .\play.ps1 -GpuRaster

# Software compatibility renderer, for diagnosis.
rtk proxy powershell -NoProfile -File .\play.ps1 -SoftwareRaster

# Bounded diagnostic boot, with a 10-second watchdog and keyboard input.
rtk proxy powershell -NoProfile -File .\run.ps1 -Seconds 30
```

The build uses Visual Studio 2026, MSVC x64, CMake, and four parallel build
jobs. The pipeline uses Python 3.12 and Capstone 5.0.9 in the toolkit's
`.venv`. Generated sources and all analysis remain specific to this project.
Measured missing callback entries are kept in the tracked
`runtime-seeds.json`; `pipeline.py` and `supplement.py` both read it.
Ghidra naming is optional and has not been run.

## Display controls

Choose **PC Settings** inside the original **Preferences** menu, available
from Single Player and the pause menu. Press Up from Driving HUD Map to
highlight PC Settings, then A to enter. On the PC page, use Left/Right on
the Page row to choose Display, Audio, Controls, or Performance. Up/Down selects a setting,
Left/Right adjusts it, and A changes it to the next value. **Apply and back**
saves the changes. B cancels edits and returns to the original preferences.
Keyboard navigation uses arrows, Z for A, and X for B.

Display settings include borderless fullscreen, window-resolution presets,
automatic/fixed render scale and 16:9/4:3 aspect. Performance includes the
frame rate cap, native DXGI VSync and the window-title FPS toggle.
Audio includes master volume and mute on focus loss.
Controls includes keyboard input, separate left/right controller deadzones,
and physical right-stick Y inversion. Changes apply immediately when saved,
except aspect ratio, which applies on the next game launch. Deadzones
apply radial filtering with rescaled travel to physical controllers. Zero
preserves the original input, including the game's own deadzones. VSync
follows the monitor refresh rate. Park mode's original 30 FPS console wait
is removed. The cap defaults to Unlimited; controller presets include 30,
40, 60, 75, 90, 120, 144, 165, 180, 240, 360, 480 and 1000 FPS.
With both VSync and a cap enabled, the lower limit governs presentation.
Custom caps from 1 to 1000 can be entered in the standalone editor.
Normal play uses continuous real time so unlocked rendering does not speed
up the simulation. Diagnostic replays can retain the original 60 Hz clock
with `RECOMP_DETERMINISTIC_CLOCK=1`.
The FPS readout appears in the window title while windowed. Settings are
stored per Windows user in `%LOCALAPPDATA%\CTTR\settings.ini`.

Local multiplayer exposes four controller ports by default. Host XInput
slots 0–3 correspond to the original game's 1P–4P join columns. Each port
keeps its own buttons, sticks, triggers and packet history, including after
handles close and reopen. Four-player race views retain the original order:
1P top-left, 2P bottom-left, 3P top-right, 4P bottom-right.
In widescreen, race position/lap indicators and speedometers use the extra
space near viewport corners. In four-player split screen, the top players'
speedometers use the outer corners; the lower players' use the inner corners
beside the center divider. Single-player meters retain their outer placement.
Boost bars are centered within each player's viewport, including split screen.
Four-player character and vehicle previews align with their menu columns;
the shared race map remains centered. The original 4:3 layout is preserved.
The keyboard shares player 1 only. The emulated
ports remain plugged in; a disconnected physical controller supplies neutral
input rather than a console unplug notification. Diagnostic overrides
`RECOMP_USB_HC`, `RECOMP_USB_PORT`, `RECOMP_USB_NDP` and `RECOMP_USB_PADS`
can change the default topology.

The standalone editor remains accessible with
`powershell -File .\play.ps1 -Settings` or the executable's `--settings`
argument. It also accepts custom window sizes and provides Restore defaults.
Its saved changes apply on the next game launch.

Explicit launcher flags override saved choices for that launch, as do
`RECOMP_*` environment overrides used by diagnostic launchers. For example,
`-WindowWidth 1920 -WindowHeight 1080 -VSync -FrameRateLimit 120 -MasterVolume 75 -MuteInBackground`.
`-FrameRateLimit 0` selects Unlimited.
Existing `-Fullscreen`, `-StandardAspect`, and `-RenderScale` flags also
override the saved values when supplied. Use `-Fullscreen:$false`,
`-VSync:$false`, or `-MuteInBackground:$false` to explicitly disable them.

Alt+Enter or F11 toggles borderless fullscreen. The window can also be resized
or maximized. Native graphics renders at an integer scale selected from the
fitted view height (1x through 4x); a 2560x1440 fullscreen view selects 3x and
renders 1440 lines of geometry on the GPU. `-RenderScale 1` through
`-RenderScale 4` fixes the scale; `-RenderScale 0` restores automatic sizing.
This follows window size, rather than changing resolution according to FPS.

16:9 is the default. Cameras preserve vertical framing while gaining width,
and menu controls fit inside the visible canvas. Other window shapes use
centered black bars. `-StandardAspect` selects 4:3. Some authored frontend
background planes expose their edges in the wider view; these assets have
not been extended. Guest framebuffer allocations remain at their original
size, and the host increases GPU target resolution separately.

## PSP and PS2 extra content

The optional imported pack adds five PSP transfer cars to character selection,
restores four driving stages in the original track menus, and provides a separate
PSP training launch. See [EXTRA_CONTENT.md](EXTRA_CONTENT.md) for the content list,
import instructions and training save profile.

## Binary facts

- Title: Crash Tag Team Racing
- Title ID: `0x56550041`, retail, version 2
- SHA-256: see `analysis/xbe.sha256`
- Entry: `0x0011D013`; image base: `0x00010000`
- Image size: `0x0037B540`; XBE file size: 3,448,832 bytes
- Kernel thunk table: `0x002B97E0`; imports: 136
- XDK libraries: build 5849
- `.text`: `0x00011000`, size `0x00231E24`
- 29 sections, including executable XDK and Bink/Dolby sections

Disassembly includes all executable sections, excluding conventional PE data
sections as defined by the toolkit. Recompilation uses recovered ABI data and
250 functions per generated file. See `BRINGUP.md` for measured results.

## Host setup

The host is copied from `templates/new-game/`, with the game's paths and entry
address filled in. The entry address resolves through `recomp_lookup()`;
this also works when the generated entry symbol changes during naming.
Project-local bridges preserve the original XDK fiber behavior using native
Windows fibers and connect the title's GPU semaphore to command execution.
The original DMA pushbuffer walker follows jumps and retains partially
submitted method packets. The software-method interrupt model is required
for its original XDK event waits.

Original binaries, assets, generated C, analysis, build products, and logs
are excluded from version control by `.gitignore`.
