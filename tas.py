"""tas.py -- drive the game like a TAS tool from outside the process.

The game side (src/tas_bridge.c) exposes files; this is the other end.

  python tas.py boot [-Fullscreen ...]        start the game with the harness on
  python tas.py status                        frame, fps, pad, RNG, recording
  python tas.py press a[:frames] b            press buttons at the next frame
  python tas.py hold rt                       hold until release
  python tas.py axis lx=0.7 [ly=0]            set analog levels
  python tas.py release [all|rt|lx]           release a hold
  python tas.py seed 12345                    pin the CRT rand state
  python tas.py shot [name]                   capture one frame as a BMP
  python tas.py script logs/tas/movie.txt     hot-load a playback script
  python tas.py record on|off                 record the pad per frame
  python tas.py wait-frames N [--timeout S]   block until the frame counter
  python tas.py wait-quiet S                  block until fps settles
  python tas.py log [N]                       tail the boot log (TAS/GPU lines)
  python tas.py quit                          close the game cleanly
  python tas.py run SCRIPT [--seed N] [--timeout S] [--shots-every N] [--keep]
                                              boot, play a script, screenshot
                                              along the way, quit at the end

Script lines (see TAS.md): frame-indexed input, e.g.

    120 a                # press A at frame 120 for 3 frames
    120-400 lx=0.75      # steer 75% right from frame 120 to 400
    f 1500 D=10 A=FF,0,...   full state, the format record writes

Everything lives in logs/tas/ so one directory holds a session.

The title runs unlocked, so RECOMP_TAS_RECORD now writes time codes
instead of frames. The time dialect in one look:

    units ms             # switch bare-number event lines to milliseconds
    k 4100 D=00 A=...    # full pad state at t=4.1 s of emulated time
    1200 a               # press A at t=1.2 s for 120 ms (units ms)
"""
import argparse
import csv
import ctypes
import json
import os
import re
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parent
TAS = ROOT / "logs" / "tas"
CMDS = TAS / "cmds.txt"
STATUS = TAS / "status.json"
RECORD = TAS / "record.txt"
SHOTS = TAS / "shot"
PIDFILE = TAS / "session.pid"
STDERR = ROOT / "logs" / "boot.stderr.log"

DEFAULT_PLAY_ARGS = ["-TestInput", "-CaptureFrames", "-CapturePrefix", "logs/tas/shot"]


def _ensure_dirs():
    TAS.mkdir(parents=True, exist_ok=True)


def _append_cmd(line):
    _ensure_dirs()
    with CMDS.open("a", encoding="utf8") as f:
        f.write(line + "\n")


def _read_status():
    try:
        text = STATUS.read_text(encoding="utf8", errors="replace").strip()
        return json.loads(text.splitlines()[-1]) if text else None
    except (FileNotFoundError, json.JSONDecodeError):
        return None


def _game_pid():
    """The pid of the running game process, via tasklist (no psutil needed)."""
    out = subprocess.run(
        ["tasklist", "/FI", "IMAGENAME eq crash_tag_team_racing.exe", "/FO", "CSV", "/NH"],
        capture_output=True, text=True).stdout
    for line in out.splitlines():
        parts = [p.strip('"') for p in line.split('","')]
        if parts and "crash_tag_team_racing" in parts[0].lower():
            return int(parts[1])
    return None


def cmd_boot(args):
    _ensure_dirs()
    CMDS.write_text("", encoding="utf8")
    for stale in TAS.glob("shot-*.bmp"):
        stale.unlink()
    # Renamed captures from an earlier run would ride along into the copy
    # step of a new one; clear them with the rest of the capture state.
    for stale in list(TAS.glob("run-f*.bmp")) + list(TAS.glob("run-g*.bmp")):
        stale.unlink()
    # Live-session recording (python tas.py boot --shots-every N): a full
    # frame-capture schedule the game drives itself on its own present
    # counter, so no host polling decides which frames get taken.
    if getattr(args, "shots_every", None):
        every = max(1, args.shots_every)
        max_targets = 24000
        cap = getattr(args, "capture_max", None) or max_targets
        targets = list(range(1, (max_targets + 1) * every, every))[:max_targets]
        (TAS / "shots.txt").write_text("".join(f"{v}\n" for v in targets),
                                       encoding="utf8")
        os.environ["RECOMP_TAS_SHOTS"] = "logs/tas/shots.txt"
        os.environ["RECOMP_FB_CAPTURE_MAX"] = str(cap)
    else:
        os.environ.pop("RECOMP_TAS_SHOTS", None)
        os.environ.pop("RECOMP_FB_CAPTURE_MAX", None)
    # The capture arm lives in this file and the capture CSV appends: a run
    # must not inherit a previous session's target or rows.
    for stale in (TAS / "shot.flag", TAS / "shot.flag.tmp", TAS / "shot.csv"):
        if stale.exists():
            stale.unlink()
    if RECORD.exists() and RECORD.stat().st_size:
        n = 1
        while (TAS / f"record-{n}.txt").exists():
            n += 1
        RECORD.rename(TAS / f"record-{n}.txt")
    env = dict(os.environ)
    env["RECOMP_TAS_CMDS"] = "logs/tas/cmds.txt"
    env["RECOMP_TAS_STATUS"] = "logs/tas/status.json"
    env["RECOMP_TAS_RECORD"] = "logs/tas/record.txt"
    if args.script:
        env["RECOMP_TAS_SCRIPT"] = "@" + str(Path(args.script).resolve())
    if args.seed is not None:
        env["RECOMP_TAS_SEED"] = str(args.seed)
    play_args = DEFAULT_PLAY_ARGS + (args.play_args.split() if args.play_args else [])
    proc = subprocess.Popen(
        ["powershell", "-NoProfile", "-ExecutionPolicy", "Bypass",
         "-File", str(ROOT / "play.ps1")] + play_args,
        cwd=str(ROOT), env=env,
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    PIDFILE.write_text(str(proc.pid), encoding="utf8")
    print(f"booted play.ps1 pid={proc.pid}; tas files in logs/tas/")
    print("watch: python tas.py status | log | shot | press ... | quit")


def cmd_status(args):
    st = _read_status()
    if not st:
        print("no status yet (game not running or harness idle)")
        return 1
    print(json.dumps(st, indent=None))
    return 0


def cmd_wait_frames(args):
    deadline = time.monotonic() + args.timeout
    last = None
    while time.monotonic() < deadline:
        st = _read_status()
        if st and (last is None or st["frame"] != last):
            last = st["frame"]
            if st["frame"] >= args.frames:
                print(f"frame {st['frame']} reached (fps {st['fps']})")
                return 0
        time.sleep(0.1)
    st = _read_status()
    print(f"timeout waiting for frame {args.frames}; "
          f"at {st['frame'] if st else 'no status'}")
    return 1


def cmd_wait_ms(args):
    """Block until the harness's own clock (tas_ms) reaches N."""
    deadline = time.monotonic() + args.timeout
    last = None
    while time.monotonic() < deadline:
        st = _read_status()
        if st and (last is None or st.get("tas_ms") != last):
            last = st.get("tas_ms")
            if last is not None and last >= args.ms:
                print(f"t {st.get('tas_ms')} ms reached "
                      f"(fps {st['fps']})")
                return 0
        time.sleep(0.1)
    st = _read_status()
    if st and st.get("tas_ms") is not None:
        print(f"timeout waiting for {args.ms} ms; at {st.get('tas_ms')} ms")
    else:
        print(f"timeout waiting for {args.ms} ms; no status")
    return 1


def cmd_press(args):
    _append_cmd("press " + args.buttons)
    print("queued press", args.buttons)


def cmd_hold(args):
    _append_cmd("hold " + args.what)
    print("queued hold", args.what)


def cmd_axis(args):
    _append_cmd("axis " + " ".join(args.pairs))
    print("queued axis", " ".join(args.pairs))


def cmd_release(args):
    _append_cmd("release " + args.what)
    print("queued release", args.what)


def cmd_seed(args):
    _append_cmd(f"seed {args.value}")
    print("queued seed", args.value)


def cmd_script(args):
    _append_cmd("script @" + str(Path(args.file).resolve()))
    print("queued script", args.file)


def cmd_record(args):
    _append_cmd(f"record {args.state}")
    print("record", args.state)


def cmd_shot(args):
    """Capture one frame. With args.frame (the title's present counter) the
    game captures on the first present at or after that flip: the same
    request in two runs of a replay lands on the same present. Without it,
    capture the first present after now (interactive use)."""
    _ensure_dirs()
    before = {p.stat().st_mtime for p in TAS.glob("shot-*.bmp")}
    frame = getattr(args, "frame", None)
    if frame is None:
        st = _read_status()
        frame = st["frame"] if st else 0
    # Atomic replace: the game's present loop reads this file every flip, so
    # a truncate-then-write window could be seen as an empty (legacy) flag.
    tmp = TAS / "shot.flag.tmp"
    tmp.write_text(str(int(frame)))
    os.replace(tmp, TAS / "shot.flag")
    deadline = time.monotonic() + 8
    while time.monotonic() < deadline:
        fresh = [p for p in TAS.glob("shot-*.bmp") if p.stat().st_mtime > (max(before) if before else 0)]
        if fresh:
            newest = max(fresh, key=lambda p: p.stat().st_mtime)
            if args.name:
                target = TAS / (args.name + ".bmp")
                os.replace(newest, target)
                newest = target
            print(newest)
            return 0
        time.sleep(0.15)
    print("no capture arrived (is RECOMP_FB_CAPTURE armed? did the game flip?)")
    return 1


def cmd_wait_quiet(args):
    """Block until fps settles (menus/loading done) or timeout."""
    deadline = time.monotonic() + args.timeout
    stable_since = None
    while time.monotonic() < deadline:
        st = _read_status()
        if st and st["fps"] >= args.fps:
            if stable_since is None:
                stable_since = time.monotonic()
            elif time.monotonic() - stable_since >= args.seconds:
                print(f"settled: fps {st['fps']} frame {st['frame']}")
                return 0
        else:
            stable_since = None
        time.sleep(0.25)
    st = _read_status()
    print(f"timeout waiting for settle (last: {st})")
    return 1


def cmd_log(args):
    if not STDERR.exists():
        print("no boot log yet")
        return 1
    lines = STDERR.read_text(encoding="utf8", errors="replace").splitlines()
    keep = ("[TAS]", "[GPU PERF]", "[GPU SYNC]", "[INPUT]", "[BOOT]",
            "FATAL", "fatal", "unresolved", "Error", "error")
    picked = [l for l in lines if any(k in l for k in keep)]
    for l in picked[-args.lines:]:
        print(l)
    return 0


def _game_window():
    """HWND of the game's visible top-level window, found by process id."""
    pid = _game_pid()
    if not pid:
        return None
    user32 = ctypes.windll.user32
    found = []
    EnumWindowsProc = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)

    def on_window(hwnd, _lparam):
        owner = wintypes.DWORD()
        user32.GetWindowThreadProcessId(hwnd, ctypes.byref(owner))
        if owner.value == pid and user32.IsWindowVisible(hwnd):
            found.append(hwnd)
        return True

    user32.EnumWindows(EnumWindowsProc(on_window), 0)
    return found[0] if found else None


def cmd_size(args):
    """Resize the game window so its client area is exactly WxH -- 640x480
    for a 480p 4:3 run."""
    ctypes.windll.user32.SetProcessDPIAware()
    hwnd = _game_window()
    if not hwnd:
        print("game window not found (is the game running?)")
        return 1
    w, h = (int(v) for v in args.size.lower().split("x"))
    user32 = ctypes.windll.user32
    GWL_STYLE = -16
    WS_OVERLAPPEDWINDOW = 0x00CF0000
    style = user32.GetWindowLongW(hwnd, GWL_STYLE) or WS_OVERLAPPEDWINDOW

    class RECT(ctypes.Structure):
        _fields_ = [("left", ctypes.c_long), ("top", ctypes.c_long),
                    ("right", ctypes.c_long), ("bottom", ctypes.c_long)]

    rect = RECT(0, 0, w, h)
    user32.AdjustWindowRect(ctypes.byref(rect), style, False)
    outer_w, outer_h = rect.right - rect.left, rect.bottom - rect.top
    SWP_NOZORDER = 0x0004
    user32.SetWindowPos(hwnd, None, 60, 60, outer_w, outer_h, SWP_NOZORDER)
    print(f"window resized to {w}x{h} client (outer {outer_w}x{outer_h})")
    return 0


def _wait_log(pattern, timeout, want=None):
    """Wait for a regex in the boot log; optionally for its float capture to
    cross a threshold (the boot_to_title scene check)."""
    deadline = time.monotonic() + timeout
    offset = 0
    rx = re.compile(pattern)
    while time.monotonic() < deadline:
        try:
            with STDERR.open(errors="replace") as f:
                f.seek(offset)
                lines = f.readlines()
                offset = f.tell()
        except FileNotFoundError:
            lines = []
        for line in lines:
            m = rx.search(line)
            if m:
                if want is None or float(m.group(1)) >= want:
                    return m
        time.sleep(0.5)
    return None


def _wait_park_signature(timeout, start_offset=0):
    """Poll the boot log for the park's render signature: a GPU PERF line
    with hardware_batches/frame >= 10, which menus and movies never reach."""
    rx = re.compile(r"hardware_batches/frame=([0-9.]+)")
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        try:
            tail = STDERR.read_text(errors="replace").splitlines()[-60:]
        except FileNotFoundError:
            tail = []
        for line in tail:
            m = rx.search(line)
            if m and float(m.group(1)) >= 10:
                return True
        time.sleep(1)
    return False


def _skip_intro_to_title(timeout):
    """Press A/Start alternately while the intro FMVs play.

    The title scene draws 40+ hardware batches per frame; every movie stage
    draws under 10 (the loop logs them at 2). Skips fire from first boot or
    a later boot with a title screen, never early enough to disturb the
    title itself: presses stop the moment the title signature is seen.
    Returns (batches, elapsed_s, presses) or None on timeout.
    """
    rx = re.compile(r"hardware_batches/frame=([0-9.]+)")
    deadline = time.monotonic() + timeout
    offset = 0
    movie_seen = False
    next_press = time.monotonic()
    presses = 0
    alt = ["a:10", "start:10"]
    while time.monotonic() < deadline:
        try:
            with STDERR.open(errors="replace") as f:
                f.seek(offset)
                lines = f.readlines()
                offset = f.tell()
        except FileNotFoundError:
            lines = []
        for line in lines:
            m = rx.search(line)
            if not m:
                continue
            b = float(m.group(1))
            if b < 10:
                movie_seen = True
            elif movie_seen and b >= 40:
                return b, time.monotonic() - (deadline - timeout), presses
        now = time.monotonic()
        if movie_seen and now >= next_press:
            _append_cmd(f"press {alt[presses % 2]}")
            presses += 1
            next_press = now + 1.2
        time.sleep(0.35)
    return None


def cmd_to_park(args):
    """The repeatable boot procedure: title -> load -> resume -> park.

    Steps fire on observed state (GPU batch counts, settle waits), never on
    fixed sleeps alone, so the same procedure lands in the park on a slow
    boot and a fast one. Screenshots at each milestone land in logs/tas/.
    """
    def shot(name):
        cmd_shot(argparse.Namespace(name=name))

    print("skipping the intro movies (A/Start alternately) "
          "until the title scene (GPU batches >= 40)...")
    t0 = time.monotonic()
    hit = _skip_intro_to_title(args.timeout)
    if hit is None:
        print("title scene never appeared")
        return 1
    batches, elapsed, presses = hit
    print(f"title scene after {elapsed:.1f}s "
          f"({presses} skip presses, {batches:.0f} batches)")
    shot("to-park-1-title")
    _append_cmd("press start:20")
    time.sleep(5)

    _append_cmd("press a:10")            # Load Successful -> OK
    time.sleep(4)
    shot("to-park-2-menu")

    _append_cmd("press a:12")            # RESUME GAME -> signpost
    time.sleep(5)
    shot("to-park-3-signpost")

    _append_cmd("press a:12")            # SINGLE PLAYER -> board
    time.sleep(5)
    shot("to-park-4-board")

    _append_cmd("press a:12")            # ENTER THE PARK -> confirm dialog
    # The dialog opens a beat after the press; a blind right+A can race it.
    # Confirm with d-pad and stick, then look for the park's render signature
    # (menus draw 2-4 batches per frame, the park 10+), retrying the choice.
    for attempt in range(3):
        time.sleep(3)
        shot(f"to-park-confirm-{attempt}")
        _append_cmd("press right:8")     # NO -> YES
        _append_cmd("axis lx=1")         # the dialog navigates by stick too
        time.sleep(0.8)
        _append_cmd("axis lx=0")
        time.sleep(0.5)
        _append_cmd("press a:12")        # YES: enter
        print(f"confirm attempt {attempt + 1}; waiting for the park scene...")
        if _wait_park_signature(20):
            break
    else:
        print("park never appeared after 3 confirm attempts")
        return 1
    print("park scene detected; letting the arrival cutscene play...")
    cmd_wait_quiet(argparse.Namespace(fps=25.0, seconds=3.0,
                                      timeout=args.timeout))
    time.sleep(4)
    shot("to-park-5-park")
    st = _read_status()
    print(f"in park: frame {st['frame'] if st else '?'}")
    return 0


def cmd_quit(args):
    _append_cmd("quit")
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        if _game_pid() is None:
            print("game exited")
            return 0
        time.sleep(0.3)
    pid = _game_pid()
    if pid:
        subprocess.run(["taskkill", "/PID", str(pid), "/F"], capture_output=True)
        print(f"forced kill of pid {pid}")
    return 0


def _rename_shots_by_grain():
    """Name captures by the flip count (present index) they were taken at,
    from the capture CSV's flips column. Same name in two runs = same
    present of the same replay; a name that appears in only one run says
    the capture fired at a different instant there, visibly, instead of
    lying inside an identically named pair."""
    csvp = TAS / "shot.csv"
    if not csvp.exists():
        return 0
    flips_by_seq = {}
    with csvp.open(encoding="utf8") as fh:
        for row in csv.DictReader(fh):
            flips_by_seq[int(row["seq"])] = int(row["flips"])
    n = 0
    for p in sorted(TAS.glob("shot-*.bmp")):
        try:
            seq = int(p.stem.split("-")[-1])
        except ValueError:
            continue
        flips = flips_by_seq.get(seq)
        if flips is None:
            continue
        os.replace(p, TAS / f"run-f{flips:08d}.bmp")
        n += 1
    return n


def cmd_run(args):
    last_frame = 0
    last_ms = 0
    units_ms = False
    for line in Path(args.script).read_text(encoding="utf8").splitlines():
        s = line.strip()
        if s.startswith("units"):
            units_ms = s.split()[1].lower().startswith("ms")
            continue
        if s.startswith("k ") or s.startswith("K "):
            last_ms = max(last_ms, int(s.split()[1]))
            continue
        if s.startswith("f ") and " " in s[2:]:
            last_frame = max(last_frame, int(s.split()[1]))
        elif s and s[0].isdigit():
            token = s.split("-")[0].split()[0]
            if token.isdigit():
                if units_ms:
                    last_ms = max(last_ms, int(s.split()[1]) if "-" in s
                                  else int(token))
                else:
                    last_frame = max(last_frame, int(token))
    kind = "ms" if last_ms else "frames"
    ends = f"{last_ms} ms" if last_ms else f"frame {last_frame}"
    print(f"script {args.script}: ends at {ends} ({kind})")

    boot_ns = argparse.Namespace(script=args.script, seed=args.seed,
                                 play_args=args.play_args if args.play_args else [],
                                 shots_every=args.shots_every or 0,
                                 capture_max=0)
    cmd_boot(boot_ns)

    deadline = time.monotonic() + args.timeout
    result = 1
    seen_game = False
    game_deadline = time.monotonic() + 30
    while time.monotonic() < deadline:
        # play.ps1 spawns the exe a beat after Popen returns; comparing
        # against a process that has not started yet once ended every replay
        # with an instant "game process ended". Wait for the first sighting.
        if not seen_game:
            if _game_pid() is not None:
                seen_game = True
            elif time.monotonic() > game_deadline:
                print("game process never appeared after 30s "
                      "(check logs/boot.stderr.log)")
                break
            time.sleep(0.25)
            continue
        st = _read_status()
        if st:
            # A time-coded script ends when the harness's own clock (tas_ms
            # in the status line) reaches the last recorded event: frame
            # counters lie when the title runs unlocked. Frame-based
            # scripts keep the old end condition.
            if last_ms:
                if st.get("tas_ms", 0) >= last_ms:
                    result = 0
                    break
            elif st["frame"] >= last_frame:
                result = 0
                break
        if _game_pid() is None:
            print("game process ended before the script finished "
                  "(check logs/boot.stderr.log)")
            break
        time.sleep(0.25)
    else:
        print(f"timeout after {args.timeout}s")

    shots_taken = _rename_shots_by_grain()
    print(f"{shots_taken} screenshot(s) in logs/tas/")
    if not args.keep:
        cmd_quit(argparse.Namespace())
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("boot"); p.add_argument("--script"); p.add_argument("--seed", type=int)
    p.add_argument("--play-args", default="")
    p.add_argument("--shots-every", type=int, default=0,
                   help="record every Nth present as a BMP (live session)")
    p.add_argument("--capture-max", type=int, default=0,
                   help="max captures in a live session (default 24000)")
    p.set_defaults(fn=cmd_boot)

    p = sub.add_parser("status"); p.set_defaults(fn=cmd_status)

    p = sub.add_parser("wait-frames")
    p.add_argument("frames", type=int); p.add_argument("--timeout", type=float, default=120)
    p.set_defaults(fn=cmd_wait_frames)

    p = sub.add_parser("wait-ms")
    p.add_argument("ms", type=int)
    p.add_argument("--timeout", type=float, default=240)
    p.set_defaults(fn=cmd_wait_ms)

    p = sub.add_parser("press"); p.add_argument("buttons"); p.set_defaults(fn=cmd_press)
    p = sub.add_parser("hold"); p.add_argument("what"); p.set_defaults(fn=cmd_hold)
    p = sub.add_parser("axis"); p.add_argument("pairs", nargs="+"); p.set_defaults(fn=cmd_axis)
    p = sub.add_parser("release"); p.add_argument("what", nargs="?", default="all")
    p.set_defaults(fn=cmd_release)

    p = sub.add_parser("seed"); p.add_argument("value", type=int); p.set_defaults(fn=cmd_seed)
    p = sub.add_parser("script"); p.add_argument("file"); p.set_defaults(fn=cmd_script)
    p = sub.add_parser("record"); p.add_argument("state", choices=["on", "off"])
    p.set_defaults(fn=cmd_record)

    p = sub.add_parser("shot"); p.add_argument("name", nargs="?"); p.set_defaults(fn=cmd_shot)

    p = sub.add_parser("size"); p.add_argument("size"); p.set_defaults(fn=cmd_size)
    p = sub.add_parser("to-park"); p.add_argument("--timeout", type=float, default=240)
    p.set_defaults(fn=cmd_to_park)

    p = sub.add_parser("wait-quiet")
    p.add_argument("--fps", type=float, default=25.0)
    p.add_argument("--seconds", type=float, default=2.0)
    p.add_argument("--timeout", type=float, default=180)
    p.set_defaults(fn=cmd_wait_quiet)

    p = sub.add_parser("log"); p.add_argument("lines", type=int, nargs="?", default=40)
    p.set_defaults(fn=cmd_log)

    p = sub.add_parser("quit"); p.set_defaults(fn=cmd_quit)

    p = sub.add_parser("run"); p.add_argument("script")
    p.add_argument("--seed", type=int)
    p.add_argument("--timeout", type=float, default=600)
    p.add_argument("--shots-every", type=int, default=0)
    p.add_argument("--keep", action="store_true")
    p.add_argument("--play-args", default="")
    p.set_defaults(fn=cmd_run)

    args = ap.parse_args()
    sys.exit(args.fn(args) or 0)


if __name__ == "__main__":
    main()
