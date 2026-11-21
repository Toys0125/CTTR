"""Install CTTR bonus content from the user's local PSP/PS2 images.

Original disc files are read only. A completed pack is activated by a marker
written last; any unsupported conversion aborts before activation.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
import struct
import tempfile

from content_sources import Region, cement_key, iso_files, rcf_inventory, rcf_members, write_rcf
from content_ui import extend_frontend, extend_ingame
from p3d_convert import convert_ps2_p3d, parse_chunks
from psp_p3d_convert import convert_psp_p3d

TRANSFER_CARS = ("testcar4", "ncroadst", "pasadenaspeed", "cuhalftr", "ninacar")
STAGES = {
    "bonus1_arena": "bonus1/bonus1a.rcf",
    "bonus11": "bonus/bonus11.rcf",
    "bonus2_arena": "bonus2/bonus2a.rcf",
    "egypt_arena": "egypt/egypta.rcf",
    "onfoot_tutorial": "onfoot/onfoot7.rcf",
}


def patch_startup(data):
    text = data.decode("ascii")
    begin, end = text.index("function GetCarList()"), text.index("function GetLevelList()")
    cars = text[begin:end]
    expected = "if(Platform==\"PS2\" and unlocked)"
    if cars.count(expected) != 5:
        raise ValueError("Unsupported transfer-vehicle script")
    cars = cars.replace(expected, "if(true) -- PC: imported PSP transfer entitlement")
    text = text[:begin] + cars + text[end:]
    old = '["bonus2_arena"]={"arena","bouns2/bonus2a"}'
    if text.count(old) != 2:
        raise ValueError("Unsupported bonus-arena alias table")
    text = text.replace(old, '["bonus2_arena"]={"arena","bonus2/bonus2a"}')
    old = '{"solar_arena",ThemeSolar,TypeStunt,5,true}}'
    if text.count(old) != 1:
        raise ValueError("Unsupported original level list")
    text = text.replace(old, '{"solar_arena",ThemeSolar,TypeStunt,5,true},\n'
                        '{"bonus11",ThemeFairy,TypeRace,3,true},\n'
                        '{"bonus2_arena",ThemeFairy,TypeBattle,10,true}}')
    anchor = "end\nfunction GetLevelType(level)"
    if text.count(anchor) != 1:
        raise ValueError("Unsupported platform level table")
    text = text.replace(anchor, 'end\nLevelTypes["onfoot_tutorial"]={"platforming","onfoot/onfoot7"}\nfunction GetLevelType(level)')
    anchor = 'OnFootManager_Get().SetLevelName(6,"onfoot_tutorial")'
    if text.count(anchor) != 1:
        raise ValueError("Unsupported training-region table")
    # Xbox persists six park regions. Training runs in a separate save profile
    # and uses its first region slot; never write a seventh name past the
    # native six-pointer array or alter the retail save format.
    block = 'if(Platform=="PSP" or Platform=="GC")\nthen\n' + anchor + '\nend'
    if text.count(block) != 1:
        raise ValueError("Unsupported training-region conditional")
    text = text.replace(block, block + '\nif(OptionManager_Get().GetStartingLevel()=="onfoot_tutorial")then\n'
                        'OnFootManager_Get().SetLevelName(0,"onfoot_tutorial")\nend')
    return text.encode("ascii")


def patch_frontend_script(data):
    old = b'if(Platform=="PSP" or(Platform=="PS2" and PlayerData_Get().GetPSPPS2Unlocked()))'
    if data.count(old) != 2:
        raise ValueError("Unsupported transfer preview load/unload script")
    return data.replace(old, b'if(true) -- PC: load/unload the five imported transfer previews')


def patch_bonus_theme(data):
    old = b'local theme=string.gsub(level,"%d+","")'
    if old not in data:
        raise ValueError("Missing native driving theme selection")
    return data.replace(old, old + b'\nif(level=="bonus11")then theme="fairy" end')


def patch_common_script(data):
    old = b"function LoadSkybox(level)"
    if data.count(old) != 1:
        raise ValueError("Unsupported shared skybox loader")
    return data.replace(old, old + b'\nif(level=="bonus11")then level="fairy1" end')


def patch_bonus_arena_objects(data, track):
    """Supply the omitted battle-AI descriptor using the stage's own bounds.

    Native ArenaGridDesc.Set takes X origin, Z origin, Z rows, X columns.
    The battle controller fixes cells at 20 world units and filters them
    against world collision before building its eight-neighbor path graph.
    """
    if b"ArenaGridDesc" in data:
        raise ValueError("Bonus arena already has an authored navigation grid")
    points = []

    def collect(chunks):
        for chunk in chunks:
            if chunk.kind == 0x10005:
                if len(chunk.body) < 4:
                    raise ValueError("Truncated arena position stream")
                count, = struct.unpack_from("<I", chunk.body)
                if len(chunk.body) != 4 + count * 12:
                    raise ValueError("Invalid arena position stream")
                points.extend(struct.iter_unpack("<3f", chunk.body[4:]))
            collect(chunk.children)

    collect(parse_chunks(track))
    for match in re.finditer(rb"this\.SetPosition\(([^)]+)\)", data):
        values = tuple(float(value) for value in match[1].split(b","))
        if len(values) != 3:
            raise ValueError("Invalid arena spawn position")
        points.append(values)
    if not points or not all(math.isfinite(v) for point in points for v in point):
        raise ValueError("Missing or nonfinite arena bounds")
    min_x = (math.floor(min(p[0] for p in points) / 20) - 1) * 20
    max_x = (math.ceil(max(p[0] for p in points) / 20) + 1) * 20
    min_z = (math.floor(min(p[2] for p in points) / 20) - 1) * 20
    max_z = (math.ceil(max(p[2] for p in points) / 20) + 1) * 20
    rows, columns = (max_z - min_z) // 20, (max_x - min_x) // 20
    if not (0 < rows <= 256 and 0 < columns <= 256):
        raise ValueError("Unsupported arena navigation dimensions")
    return data + (f"\nBeginObject ArenaGridDesc GridDesc\n"
                   f"this.Set({min_x:.1f},{max_z:.1f},{rows},{columns})\n"
                   "EndObject\n").encode("ascii")


def patch_archive(source, destination, replacements):
    """Preserve all original records, appending replacements with new bounds."""
    inv = rcf_inventory(source)
    expected_keys = {cement_key(name): data for name, data in replacements.items()}
    if not expected_keys.keys() <= {key for key, _, _ in inv["entries"]}:
        raise ValueError("Replacement file missing from original archive")
    destination.parent.mkdir(parents=True, exist_ok=True)
    if source.offset:
        raise ValueError("Patch source must be a loose original Xbox archive")
    with source.path.open("rb") as src, destination.open("xb") as dst:
        shutil.copyfileobj(src, dst, 1024 * 1024)
        new_entries = []
        for key, offset, size in inv["entries"]:
            if key in expected_keys:
                dst.seek(0, 2)
                dst.write(b"\0" * ((-dst.tell()) % 2048))
                offset = dst.tell()
                value = expected_keys[key]
                dst.write(value)
                size = len(value)
            new_entries.append((key, offset, size))
        dst.seek(60)
        for entry in new_entries:
            dst.write(struct.pack("<III", *entry))
    members = rcf_members(Region(destination))
    for name, data in replacements.items():
        member = members[name]
        if member.read(0, member.size) != data:
            raise ValueError("Patched archive failed readback")


def index_archives(files):
    index = {}
    for name, source in sorted(files.items()):
        if name.endswith(".rcf"):
            for member_name, member in rcf_members(source).items():
                index.setdefault(member_name, member)
    return index


def read(member):
    return member.read(0, member.size)


def install(psp_path, ps2_path, xbox_path, output):
    output = Path(output).resolve()
    if output.exists():
        raise ValueError(f"Output already exists: {output}; choose a new pack directory")
    psp_files, ps2_files = iso_files(psp_path), iso_files(ps2_path)
    if b"ULUS10044" not in read(psp_files["psp_game/param.sfo"]):
        raise ValueError("Expected USA PSP CTTR disc ULUS10044")
    if b"SLUS_211.91" not in read(ps2_files["system.cnf"]):
        raise ValueError("Expected USA PS2 CTTR disc SLUS-21191")
    xbox_path = Path(xbox_path)
    xbox_files = {p.relative_to(xbox_path).as_posix().lower(): Region(p) for p in xbox_path.rglob("*.rcf")}
    print("Indexing verified Cement filenames...", flush=True)
    indexes = {"psp": index_archives(psp_files), "ps2": index_archives(ps2_files), "xbox": index_archives(xbox_files)}
    # The transfer content is already present as native Xbox art. Verify both
    # images agree on the five script-entitled vehicle IDs before exposing it.
    for platform in ("psp", "ps2", "xbox"):
        script = read(indexes[platform]["design/startup.god"])
        for car in TRANSFER_CARS:
            if car.encode() not in script:
                raise ValueError(f"Missing {platform} transfer vehicle: {car}")
            parts = ("", "_frontend") if platform == "psp" else ("_base", "_chassis", "_frontend")
            for part in parts:
                name = f"art/cars/{car}/{car}{part}.p3d"
                if name not in indexes[platform]:
                    raise ValueError(f"Missing {platform} vehicle art: {name}")
    output.parent.mkdir(parents=True, exist_ok=True)
    staging = Path(tempfile.mkdtemp(prefix=output.name + ".staging-", dir=output.parent))
    manifest = {"schema": 1, "installed": True, "sources": {}, "vehicles": list(TRANSFER_CARS), "stages": [], "files": []}
    for name, path in (("psp", psp_path), ("ps2", ps2_path)):
        source = Path(path)
        manifest["sources"][name] = {"path": str(source.resolve()), "size": source.stat().st_size}
    try:
        for level, archive in STAGES.items():
            platform = "xbox" if level == "egypt_arena" else ("psp" if level == "onfoot_tutorial" else "ps2")
            files = {}
            prefix = "art/levels/" + level + "/"
            for name, member in indexes[platform].items():
                if name.startswith(prefix) and name.endswith(".p3d"):
                    # The supplied editions are USA; preserve all shared art,
                    # while omitting unrelated translated track duplicates.
                    if re.search(r"track_(dutch|french|german|italian|japan(?:ese)?|spanish)", name):
                        continue
                    value = read(member)
                    converted = (value if platform == "xbox" else
                                 convert_psp_p3d(value) if platform == "psp" else convert_ps2_p3d(value))
                    files[name] = converted
                    manifest["files"].append({"path": name, "source": platform,
                                              "input_sha256": hashlib.sha256(value).hexdigest(),
                                              "output_sha256": hashlib.sha256(converted).hexdigest()})
            if not all(prefix + suffix in files for suffix in ("track_english.p3d", "props.p3d")):
                raise ValueError(f"Incomplete stage art: {level}")
            # Native four-player arena setup requests these reduced-detail
            # names. Reuse the verified full asset when no authored LOD exists.
            if level.endswith("_arena"):
                files.setdefault(prefix + "track_english_low_poly.p3d", files[prefix + "track_english.p3d"])
                files.setdefault(prefix + "propspsp.p3d", files[prefix + "props.p3d"])
            # Keep native Xbox gameplay/collision scripts, not platform-specific
            # sound/hardware setup from the other console.
            design_source = indexes["psp"] if level == "onfoot_tutorial" else indexes["xbox"]
            for name, member in design_source.items():
                if name.startswith("design/levels/" + level + "/"):
                    files[name] = read(member)
            if level == "bonus2_arena":
                from content_arena import repair_bonus2_spawns
                objects = "design/levels/bonus2_arena/objects.god"
                files[objects] = repair_bonus2_spawns(
                    files[objects], files[prefix + "track_english.p3d"],
                    read(indexes["xbox"]["design/levels/fairy_arena/objects.god"]))
                files[objects] = patch_bonus_arena_objects(files[objects], files[prefix + "track_english.p3d"])
            write_rcf(staging / archive, files)
            manifest["stages"].append({"id": level, "archive": archive, "source": platform, "members": len(files)})
            if level == "bonus2_arena":
                manifest["stages"][-1]["repairs"] = [
                    "collision-validated eight-player spawn layout",
                    "battle navigation grid derived from stage bounds"]
            print(f"Converted {level}: {len(files)} members", flush=True)
        # Map and menu resources are built from the actual imported geometry.
        from content_maps import build_bonus_maps
        maps, images, map_points = build_bonus_maps(indexes["ps2"], indexes["xbox"])
        # Add the actual HUD map to the bonus circuit's already-built pack.
        circuit = staging / STAGES["bonus11"]
        circuit_files = {name: read(member) for name, member in rcf_members(Region(circuit)).items()}
        circuit_files.update(maps)
        updated = circuit.with_suffix(".complete.rcf")
        write_rcf(updated, circuit_files)
        circuit.unlink()
        updated.rename(circuit)
        startup = patch_startup(read(indexes["xbox"]["design/startup.god"]))
        frontend = extend_frontend(read(indexes["xbox"]["art/frontend/frontend.p3d"]), images)
        driving = patch_bonus_theme(read(indexes["xbox"]["design/levels/common/driving.god"]))
        old = b"screen.SetHudMapStartLinePoints(35.5,24.5,35.5,19.5)"
        if driving.count(old) != 1:
            raise ValueError("Unsupported bonus circuit map calibration")
        driving = driving.replace(old, ("screen.SetHudMapStartLinePoints(" + ",".join(f"{v:.5f}" for v in map_points) + ")").encode())
        replacements = {"design/startup.god": startup, "art/frontend/frontend.p3d": frontend,
                        "design/levels/common/driving.god": driving,
                        "design/levels/common/minigame.god": patch_bonus_theme(read(indexes["xbox"]["design/levels/common/minigame.god"])),
                        "design/levels/common/common.god": patch_common_script(read(indexes["xbox"]["design/levels/common/common.god"])),
                        "design/levels/common/frontend.god": patch_frontend_script(read(indexes["xbox"]["design/levels/common/frontend.god"]))}
        for screen in ("driving", "arena"):
            name = f"art/frontend/{screen}.p3d"
            replacements[name] = extend_ingame(read(indexes["xbox"][name]))
        # Retail stage archives bundle their own copies of shared cars, actors,
        # scripts and effects. New stages have no such retail bundle. Expose
        # the original Xbox bootstrap's shared members as loose fallback files;
        # this also supplies transfer-car art missing from ordinary stage packs.
        # Never route another console's hardware/sound scripts into the runtime.
        shared_names = set()
        for source_archive in ("0/0.rcf", "sound/sound.rcf"):
            for name, member in rcf_members(xbox_files[source_archive]).items():
                if member.size and name not in shared_names:
                    shared_names.add(name)
                    destination = staging / name
                    destination.parent.mkdir(parents=True, exist_ok=True)
                    destination.write_bytes(replacements.get(name, read(member)))
        manifest["shared_xbox_members"] = len(shared_names)
        # Runtime prefers the common startup and frontend-local copies over
        # global archive0, so patch every bootstrap/resource duplicate.
        for archive in ("0/0.rcf", "common/common.rcf", "common/frontend.rcf"):
            members = rcf_members(xbox_files[archive])
            patch_archive(xbox_files[archive], staging / archive, {n: d for n, d in replacements.items() if n in members})
        (staging / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
        (staging / "installed.txt").write_text("CTTR_EXTRA_CONTENT_V1\n", encoding="ascii")
        staging.rename(output)
        print(f"Installed {output}", flush=True)
    except Exception:
        # Retain failed staging for diagnosis; it has no activation marker.
        print(f"Import incomplete; inactive staging retained at {staging}", flush=True)
        raise


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--psp-iso", required=True, type=Path)
    parser.add_argument("--ps2-iso", required=True, type=Path)
    parser.add_argument("--xbox-dir", required=True, type=Path)
    parser.add_argument("--output", type=Path, default=Path(__file__).resolve().parents[1] / "content")
    args = parser.parse_args()
    install(args.psp_iso, args.ps2_iso, args.xbox_dir, args.output)
