"""Run a combiner comparison executable in a stationary live CTTR park scene.

Build both executables with identical options, changing only nv2a_combiner.c.
Each invocation gets a copy of the original save and its own logs/captures.
"""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
import tas


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--exe", type=Path, required=True)
    parser.add_argument("--session", required=True)
    parser.add_argument("--software", action="store_true")
    parser.add_argument("--widescreen", action="store_true")
    parser.add_argument("--seconds", type=int, default=35)
    parser.add_argument("--scene", choices=["park", "title"], default="park")
    parser.add_argument("--manual-route", action="store_true",
                        help="wait for scene-ready.flag while an external driver navigates")
    args = parser.parse_args()
    if args.software and not args.manual_route:
        parser.error("software mode requires --manual-route; GPU batch signatures are unavailable")
    if args.seconds < 10:
        parser.error("use at least 10 seconds for the timed sample")
    out = ROOT / "build/performance/combiner-live" / args.session
    out.mkdir(parents=True, exist_ok=False)
    snapshot = out.parent / "save-snapshot"
    if not snapshot.exists():
        snapshot.mkdir()
        for name in ["UDATA", "TDATA"]:
            shutil.copytree(Path(os.environ["LOCALAPPDATA"]) / "xboxrecomp" / name, snapshot / name)
    shutil.copytree(snapshot, out / "save")
    env = os.environ.copy()
    env.update(RECOMP_TAS_CMDS=str(out / "cmds.txt"), RECOMP_TAS_STATUS=str(out / "status.json"),
               RECOMP_FB_CAPTURE=str(out / "shot"), RECOMP_FRAME_TIMINGS="1",
               RECOMP_SAVE_DIR=str(out / "save"), RECOMP_FRAME_RATE_LIMIT="0", RECOMP_VSYNC="0",
               RECOMP_WINDOW_WIDTH="1280", RECOMP_WINDOW_HEIGHT="720" if args.widescreen else "960", RECOMP_RENDER_SCALE="1",
               RECOMP_WIDESCREEN="1" if args.widescreen else "0", RECOMP_FULLSCREEN="0", RECOMP_MASTER_VOLUME="0",
               RECOMP_PAD_LIVE=str(out / "pads.txt"),
               RECOMP_GPU_RASTER="0" if args.software else "1",
               RECOMP_GPU_PRESENT="0" if args.software else "1",
               RECOMP_GPU_DEFER_FENCES="0" if args.software else "1")
    for name in ["RECOMP_RENDER_DIAG", "RECOMP_TAS_SCRIPT", "CTTR_TEST_STAGE", "CTTR_TEST_PLAYERS"]:
        env.pop(name, None)
    tas.TAS = out
    tas.CMDS = out / "cmds.txt"
    tas.STATUS = out / "status.json"
    tas.STDERR = out / "stderr.log"
    tas.CMDS.write_text("")
    (out / "pads.txt").write_text("")
    # Uncapped menus can complete a 12-frame press before the guest polls it.
    # Use the game's existing millisecond-based input seam for button taps.
    append_cmd = tas._append_cmd
    def command(line):
        if line.startswith("press "):
            button = line.split()[1].split(":")[0]
            with (out / "pads.txt").open("a") as stream:
                stream.write(f"p1-{button}:180\n")
        elif line.startswith("axis lx="):
            pass  # The route also taps Right; using both toggles Yes back to No.
        else:
            append_cmd(line)
    tas._append_cmd = command
    def wait_park(timeout, start_offset=0):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            lines = tas.STDERR.read_text(errors="replace").splitlines()[-150:]
            if any(float(v) >= 200 for line in lines for v in
                   re.findall(r"hardware_batches/frame=([0-9.]+)", line)):
                return True
            time.sleep(1)
        return False
    tas._wait_park_signature = wait_park
    startup = subprocess.STARTUPINFO()
    startup.dwFlags |= subprocess.STARTF_USESHOWWINDOW
    startup.wShowWindow = 0
    exe = args.exe.resolve()
    metadata = dict(exe=str(exe), exe_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(),
                    started_utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
                    environment={k: v for k,v in env.items() if k.startswith(("RECOMP_", "CTTR_"))},
                    scene=args.scene, software=args.software)
    with (out / "stdout.log").open("w") as stdout, tas.STDERR.open("w") as stderr:
        process = subprocess.Popen([str(exe)], cwd=ROOT, env=env, stdout=stdout, stderr=stderr, startupinfo=startup)
        try:
            print(f"Started {args.session}: pid {process.pid}", flush=True)
            if args.manual_route:
                deadline = time.monotonic() + 600
                while not (out / "scene-ready.flag").exists():
                    if process.poll() is not None or time.monotonic() > deadline:
                        raise RuntimeError("Scene navigation did not complete")
                    time.sleep(0.5)
            elif args.scene == "park":
                if tas.cmd_to_park(argparse.Namespace(timeout=120)):
                    raise RuntimeError("Could not reach the park")
            else:
                if tas._skip_intro_to_title(150) is None:
                    raise RuntimeError("Could not reach title")
            print("Scene ready; warming up for 15 seconds", flush=True)
            time.sleep(15)
            tas.cmd_shot(argparse.Namespace(name="before"))
            start_offset = tas.STDERR.stat().st_size
            samples = []
            for i in range(args.seconds + 1):
                status = tas._read_status()
                if process.poll() is not None:
                    raise RuntimeError(f"Game exited: {process.returncode}")
                if status:
                    samples.append(dict(host_monotonic=time.monotonic(), **status))
                (out / "samples.json").write_text(json.dumps(samples, indent=2))
                if i < args.seconds:
                    time.sleep(1)
            if len(samples) < 2:
                raise RuntimeError("No live game samples")
            first, last = samples[0], samples[-1]
            elapsed = (last["t_ms"] - first["t_ms"]) / 1000
            if elapsed <= 0 or last["frame"] <= first["frame"]:
                raise RuntimeError("Frame counter did not advance")
            with tas.STDERR.open(errors="replace") as stream:
                stream.seek(start_offset)
                lines = stream.read().splitlines()
            p95 = [float(v) for line in lines for v in re.findall(r"p95_ms=([0-9.]+)", line)]
            fps = (last["frame"] - first["frame"]) / elapsed
            metadata.update(presented_fps=fps, mean_frame_ms=1000/fps,
                            frames=last["frame"] - first["frame"], seconds=elapsed,
                            median_window_p95_ms=statistics.median(p95) if p95 else None,
                            frame_time_p95_windows=p95,
                            performance_log_lines=[l for l in lines if "[GPU PERF]" in l or "[GPU FRAME TIMES]" in l])
            (out / "result.json").write_text(json.dumps(metadata, indent=2))
            print(json.dumps(metadata, indent=2), flush=True)
            tas.cmd_shot(argparse.Namespace(name="after"))
        finally:
            tas._append_cmd("quit")
            try:
                process.wait(timeout=10)
            except subprocess.TimeoutExpired:
                process.terminate()
                process.wait(timeout=10)


if __name__ == "__main__":
    main()
