# Crash Tag Team Racing recompilation

Windows x64 static recompilation project for the USA Xbox release of Crash
Tag Team Racing. It uses [xboxrecomp](https://github.com/sp00nznet/xboxrecomp)
through the pinned `xboxrecomp/` Git submodule and checked-in integration patches
for analysis, code generation, and the Xbox runtime. This repository is not a
game distribution.

Implemented features include native D3D11/DXGI rendering, widescreen and render
scaling, PC settings, keyboard input, four local controller ports, frame-rate
controls, and an optional PSP/PS2 content overlay. Recorded gameplay checks
cover startup movies, menus, saving/loading, park movement, Mystery Island,
and Pirates of the Carburetor. These checks are not a full-game playthrough.

The frame-rate cap defaults to Unlimited. Earlier 30 FPS measurements in the
bring-up log predate uncapping and later renderer optimizations. See
[PERFORMANCE.md](PERFORMANCE.md) for recorded results and their hardware/settings,
[MODERN_HOST.md](MODERN_HOST.md) for implementation and limitations, and
[BRINGUP.md](BRINGUP.md) for historical debugging notes.

## Recorded benchmark FPS

Measured on a Ryzen 7 9800X3D and RTX 4070 running Windows 11. These are
historical averages for the scenes and settings below; loading and initial
shader compilation are excluded.

| Scene / renderer | Average FPS | Settings | Sample duration |
| --- | ---: | --- | --- |
| Main park, Tomb Town / Fairy bridge view, native GPU | 155.78 | 2560 x 1440 window, widescreen, 2x render scale (960p internal), 165 FPS cap | 65 seconds |
| Four-player Tiki Turbo, native GPU | 154.4 | 2560 x 1440, widescreen, 2x render scale (960p internal), 165 FPS cap | Two 40-second runs |
| Park entrance facing Tyrannosaurus Wrecks, native GPU | 328.77 | 1280 x 960 window, 4:3, 1x render scale (640 x 480 internal), uncapped | 35 seconds |
| Same park entrance, CPU software renderer | 8.31 | 1280 x 960 window, 4:3, 1x render scale (640 x 480 internal), uncapped | Approximately 40 seconds |

VSync was off in all runs. The four-player runs averaged 155.5 and 153.3 FPS;
their slowest one-second samples were 119 and 127 FPS. These results do not
establish a minimum frame rate across the full game.

The November 21, 2026 CPU combiner comparison measured **6.39 to 8.31 FPS**
with software rendering, a **30.0%** increase. Its paired native GPU samples
were **319.71 and 328.77 FPS**. Each renderer had one run per variant, so the
GPU difference does not establish a benefit from the CPU combiner change.
See [PERFORMANCE.md](PERFORMANCE.md) for methodology and detailed results.

## Prerequisites and original files

Use your own original game files. No disc images, extracted assets, or generated
game code are distributed here. [GAME_FILES.md](GAME_FILES.md) records SHA-256
hashes and sizes for the locally verified Xbox files and optional PSP/PS2 ISOs.
Match the pinned Xbox executable before generating code.

- Windows x64, CMake 3.20 or newer, and MSVC with the Windows SDK and C++ build tools.
- Initialize the submodule and its Python virtual environment as shown below.
  The recorded setup used Python 3.12 and Capstone 5.0.9.
- `build.ps1` currently selects the Visual Studio 18 2026 generator and invokes
  `rtk`. Install RTK to use that wrapper, or run CMake directly.

## Toolkit submodule

For an existing clone, run from this project directory:

```powershell
git submodule update --init --recursive
python tools/setup_toolkit.py
python -m venv .toolkit/xboxrecomp/.venv
./.toolkit/xboxrecomp/.venv/Scripts/python.exe -m pip install capstone==5.0.9 pytest
```

For a new clone, `git clone --recurse-submodules <project-repository-url>` works
normally. The submodule URL is https://github.com/sp00nznet/xboxrecomp.git and its
pin is the public upstream v0.18.0 commit
`37b61d589168adee3680fabd51805ee81427bf07`. Run the setup helper afterward to
prepare the CTTR runtime and optimized CPU combiners. See
[UPSTREAM_PORT.md](UPSTREAM_PORT.md) for the port, validation and build commands.

The integration commit `c1033d458cda08749b3c96d5965e150c5da9ea0f` is not yet
available from upstream. [Checked-in Git patches](patches/xboxrecomp/README.md)
and original commit metadata let the setup helper recover that exact commit
from public upstream history in the ignored `.toolkit/xboxrecomp/` checkout.
It verifies every recovered tree and commit hash and checks out that exact
validated runtime, leaving the public baseline submodule clean. Existing
tracked edits are preserved. This needs only Git and Python's standard library;
no external bundle is required. Builds and Python helpers use the prepared
checkout by default. The sibling development checkout remains separate.

To use that development checkout, select it with an absolute path before
running Python helpers and configure CMake to use the same checkout:

```powershell
$env:XBOXRECOMP_DIR = (Resolve-Path ../xboxrecomp).Path
& "$env:XBOXRECOMP_DIR/.venv/Scripts/python.exe" ./pipeline.py
cmake -S . -B build -G 'Visual Studio 18 2026' -A x64 "-DXBOXRECOMP_DIR=$env:XBOXRECOMP_DIR"
```

Python helpers and `test-toolkit.ps1` honor `XBOXRECOMP_DIR`; CMake uses it as
the default for a new build directory. An existing CMake cache retains its
toolkit path until explicitly changed with `-DXBOXRECOMP_DIR=...`. To switch
back, remove the environment override and configure with
`"-DXBOXRECOMP_DIR=$PWD/.toolkit/xboxrecomp"`. The old default cache path is
migrated automatically. Each checkout needs its own Python venv.

## Game setup and commands

1. Extract the Xbox files outside version control and copy the matching
   `default.xbe` to `game_files/default.xbe` for analysis.
2. Set `YOUR_GAME_XBE_PATH` and `YOUR_GAME_DIR` in `src/main.c` to your executable
   and extracted directory. These remain compile-time constants with developer
   defaults; there is no launcher flag for the base game directory.
3. Run the pipeline and build. Generated sources in `src/recomp/gen/` and
   `src/recomp/observed.c` are ignored, so a fresh checkout needs generation.
   Keep the analysis and runtime executables identical. The toolkit fixes
   described above are required to reproduce the working build.

From the project directory in PowerShell (using the default prepared runtime):

```powershell
# Analysis through C generation; logs go to logs/.
./.toolkit/xboxrecomp/.venv/Scripts/python.exe ./pipeline.py

# Resume generation after analysis.
./.toolkit/xboxrecomp/.venv/Scripts/python.exe ./pipeline.py --from-stage recomp

# Configure/build with symbols, MSVC x64, four jobs.
powershell -NoProfile -File ./build.ps1

# Normal launch; native graphics is the default.
powershell -NoProfile -File ./play.ps1
powershell -NoProfile -File ./play.ps1 -Fullscreen

# Diagnostic compatibility modes and bounded boot.
powershell -NoProfile -File ./play.ps1 -GpuRaster
powershell -NoProfile -File ./play.ps1 -SoftwareRaster
powershell -NoProfile -File ./run.ps1 -Seconds 30
```

To build without the RTK wrapper (adjust the generator for your compiler):

```powershell
cmake -S . -B build -G 'Visual Studio 18 2026' -A x64
cmake --build build --config RelWithDebInfo --parallel 4 --target crash_tag_team_racing
```

CMake accepts `-DXBOXRECOMP_DIR="C:/path/to/xboxrecomp"`; set the environment
variable to match for Python helpers. Generated sources and analysis remain
local. `runtime-seeds.json` stores measured callback entries used by the pipeline
and `supplement.py`. Ghidra naming is optional.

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
stored per Windows user in `%LOCALAPPDATA%\\\\CTTR\\\\settings.ini`.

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
`powershell -File .\\\\play.ps1 -Settings` or the executable's `--settings`
argument. It also accepts custom window sizes and provides Restore defaults.
Its saved changes apply on the next game launch.

Explicit launcher flags override saved choices for that launch, as do
`RECOMP_\\\*` environment overrides used by diagnostic launchers. For example,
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
PSP training launch. See [EXTRA\_CONTENT.md](EXTRA_CONTENT.md) for the content list,
import instructions and training save profile.

## Binary facts

* Title: Crash Tag Team Racing
* Title ID: `0x56550041`, retail, version 2
* XBE SHA-256: `5d3959120fbe079e12e0fdcb9afbaddcc9284af2a9102dd474bf6d6fa46c8578`
* Full original-file inventory and ISO hashes: [GAME\_FILES.md](GAME_FILES.md)
* Entry: `0x0011D013`; image base: `0x00010000`
* Image size: `0x0037B540`; XBE file size: 3,448,832 bytes
* Kernel thunk table: `0x002B97E0`; imports: 136
* XDK libraries: build 5849
* `.text`: `0x00011000`, size `0x00231E24`
* 29 sections, including executable XDK and Bink/Dolby sections

Disassembly includes all executable sections, excluding conventional PE data
sections as defined by the toolkit. Recompilation uses recovered ABI data and
250 functions per generated file. See `BRINGUP.md` for measured results.

## Host setup

The host originated from the toolkit's `templates/new-game/` template and now
includes project-specific bridges. The entry address resolves through
`recomp_lookup()`;
this also works when the generated entry symbol changes during naming.
Project-local bridges preserve the original XDK fiber behavior using native
Windows fibers and connect the title's GPU semaphore to command execution.
The original DMA pushbuffer walker follows jumps and retains partially
submitted method packets. The software-method interrupt model is required
for its original XDK event waits.

Original binaries, assets, generated C, analysis, build products, and logs
are excluded from version control by `.gitignore`.

## Validation

The Python content converters can be checked without the original discs:

```powershell
python -m unittest discover -s tools -p 'test_*.py'
```

CMake defines standalone native regression targets, including
`cttr_frame_pacing_test`, `cttr_gpu_poll_test`, `cttr_settings_test`,
`cttr_pc_menu_test`, `cttr_display_test`, and the `cttr_content\\\*_test` targets.
Build a target with `cmake --build build --config RelWithDebInfo --target <name>`
and run its executable from `build/RelWithDebInfo/`. These are explicit targets,
not an automatically registered CTest suite. Some require the toolkit headers
or libraries. `test-toolkit.ps1` runs the toolkit's disassembler/recompiler tests
and currently assumes the Visual Studio 2026 Community installation path;
adjust it for another edition/location.

## License

Project code is licensed under the [MIT License](LICENSE).
Third-party code and original game assets retain their respective licenses
and copyrights.
