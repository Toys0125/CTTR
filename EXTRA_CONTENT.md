# PSP and PS2 content

The optional `content` pack extends the original game menus with five PSP
transfer vehicles and four restored driving stages. It also supplies the PSP
on-foot training area through a separate launcher mode.

| Content | Integration |
| --- | --- |
| Crash `testcar4` | Additional Crash vehicle |
| Cortex `ncroadst` | Additional Cortex vehicle |
| Pasadena `pasadenaspeed` | Additional Pasadena vehicle |
| Crunch `cuhalftr` | Additional Crunch vehicle |
| Nina `ninacar` | Additional Nina vehicle |
| The Tragic Kingdom (`bonus1_arena`) | Battle track selection |
| Fight Like an Egyptian (`egypt_arena`) | Battle track selection |
| Bonus 11 (`bonus11`) | Race track selection |
| Bonus Arena 2 (`bonus2_arena`) | Battle track selection |
| PSP training (`onfoot_tutorial`) | `play.ps1 -PspTraining` |

The five transfer cars already have native Xbox models, physics, sounds and
frontend previews. The pack enables their PSP/PS2 entitlement locally; a PSP
connection is unnecessary. Original vehicles and progression remain available.
Bonus 11 and Bonus Arena 2 use their internal identifiers as display names
because no localized track titles were found in the supplied editions.
Bonus Arena 2's source scripts omit its battle navigation grid and place four
spawn points outside the collision surface. The import generates a bounded
navigation grid and uses the retail fairy arena's eight spawn transforms after
checking each vehicle footprint against Bonus Arena 2's actual collision mesh.

## Importing

Requires Python 3.10 or newer and Pillow (`python -m pip install Pillow`).
From the game project directory, run:

```powershell
powershell -File .\import-content.ps1 `
  -PspIso 'C:\GameDumps\PSP\Crash Tag Team Racing (USA).iso' `
  -Ps2Iso 'C:\GameDumps\PS2\Crash Tag Team Racing (USA).iso' `
  -XboxDirectory 'C:\GameDumps\Xbox\Crash Tag Team Racing (USA)'
```

Supply your own source paths using `-PspIso`, `-Ps2Iso` and `-XboxDirectory`.
The wrapper's defaults refer to the original development machine and are not
portable. [GAME_FILES.md](GAME_FILES.md) lists the measured SHA-256 hashes and
sizes of the source ISOs and extracted Xbox files. Check those before importing;
disc identifier checks alone do not establish that every source byte matches.
The importer verifies the USA disc identifiers, converts PS2/PSP geometry and
textures, builds native menu and map resources, and records member hashes in
`content/manifest.json`. Original source files are read only.
The manifest records converted-member
input/output hashes and ISO paths/sizes; it does not currently record or enforce
whole-ISO SHA-256 hashes. The optional pack contains game assets and belongs in
the ignored `content/` directory, outside version control.

An existing output directory is never overwritten. For a fresh import, pass
`-OutputDirectory build/content-new`, then point `CTTR_CONTENT_DIR` to that
directory or replace the existing pack after closing the game. A pack activates
only when its final `installed.txt` marker is present. Failed staging folders
remain inactive for diagnosis.

Launch normally with `play.ps1`; the executable discovers the project `content`
directory automatically. Set `CTTR_EXTRA_CONTENT=0` to disable the overlay.
`CTTR_CONTENT_DIR` accepts an absolute alternate pack directory. Original disc
files supply everything that the overlay does not replace.

## PSP training

```powershell
powershell -File .\play.ps1 -PspTraining
```

Training uses `%LOCALAPPDATA%\CTTR\PSPTraining` as a separate save profile.
The Xbox game persists six park regions; training temporarily uses the first
region slot within this separate profile instead of extending the save format.
Normal launches continue to use the normal save directory.

## Extra-stage results

The original progression tables have 21 course IDs. Bonus 11 and Bonus Arena 2
use isolated result records and a separate progress file for each save slot,
under the game's translated `UDATA/56550041` directory. This location follows
`RECOMP_SAVE_DIR`. The original course records and save layout remain intact.
The restored Tragic Kingdom and Egyptian arena already have native course IDs.
Reusing a save slot for a new game currently retains its extra-course results.
To reset those results, close the game and remove only that slot's
`CTTR-extra-profile-<slot>.bin` file.

## Verification

Converters have unit tests for archive bounds, filename hashes, textures,
triangle strips, hidden PS2 triangle suppression flags, culling metadata,
localized menu keys and minimap calibration. Native tests cover overlay routing,
path isolation, diagnostic startup and existing widescreen HUD behavior.

Historical local runtime captures and input scripts are under the ignored
`build/ui-review` directory and are not included in a checkout. Verification
uses the game's framebuffer capture and TAS/PadLive controller interface.
Runtime spot checks do not constitute a complete playthrough of every stage.
