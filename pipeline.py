"""Regenerate this title's analysis and C sources using the sibling toolkit."""
import argparse
import os
from pathlib import Path
import subprocess

PROJECT = Path(__file__).resolve().parent
TOOLKIT = PROJECT.parent / "xboxrecomp"
PYTHON = TOOLKIT / ".venv" / "Scripts" / "python.exe"
XBE = PROJECT / "game_files" / "default.xbe"
ANALYSIS = PROJECT / "analysis"


def main():
    stages = {
        "parse": ["tools.xbe_parser", XBE, "--json", XBE.with_name("default_analysis.json")],
        # Include executable XDK/middleware sections as well as .text.
        "disasm": ["tools.disasm", XBE, "--output", ANALYSIS / "disasm", "-v"],
        "identify": ["tools.func_id", XBE,
                     "--functions", ANALYSIS / "disasm/functions.json",
                     "--strings", ANALYSIS / "disasm/strings.json",
                     "--xrefs", ANALYSIS / "disasm/xrefs.json",
                     "--output", ANALYSIS / "func_id"],
        "abi": ["tools.abi_analysis", XBE,
                "--disasm-dir", ANALYSIS / "disasm",
                "--func-id-dir", ANALYSIS / "func_id",
                "--output-dir", ANALYSIS / "abi"],
        "recomp": ["tools.recomp", XBE, "--all", "--split", "250",
                   "--game-name", "Crash Tag Team Racing",
                   "--trace-functions", PROJECT / "trace-functions.json",
                   "--exclude-manual", ANALYSIS / "manual-overrides.c",
                   "--disasm-dir", ANALYSIS / "disasm",
                   "--func-id-dir", ANALYSIS / "func_id",
                   "--abi-dir", ANALYSIS / "abi",
                   "--output-dir", ANALYSIS / "recomp",
                   "--gen-dir", PROJECT / "src/recomp/gen"],
    }
    seeds = PROJECT / "runtime-seeds.json"
    if seeds.exists():
        stages["disasm"].extend(["--seed-functions", seeds])
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--from-stage", choices=stages, default="parse")
    parser.add_argument("--only", choices=stages)
    args = parser.parse_args()
    selected = [args.only] if args.only else list(stages)[list(stages).index(args.from_stage):]
    logs = PROJECT / "logs"
    logs.mkdir(exist_ok=True)
    env = dict(os.environ, PYTHONUTF8="1", PYTHONUNBUFFERED="1")
    for name in selected:
        log = logs / f"{name}.log"
        print(f"Starting {name}; log: {log}", flush=True)
        if name == "recomp":
            (ANALYSIS / "manual-overrides.c").write_text("\n".join(
                (PROJECT / "src" / file).read_text(encoding="utf-8")
                for file in ("fiber_bridge.c", "gpu_bridge.c", "cpu_bridge.c")), encoding="utf-8")
        with log.open("w", encoding="utf-8") as stream:
            result = subprocess.run([str(PYTHON), "-m", *map(str, stages[name])],
                                    cwd=TOOLKIT, env=env, stdout=stream,
                                    stderr=subprocess.STDOUT)
        print(f"{name}: exit {result.returncode}", flush=True)
        if result.returncode:
            print(log.read_text(encoding="utf-8")[-6000:])
            return result.returncode
        if name == "recomp":
            subprocess.run([str(PYTHON), str(PROJECT / "instrument_generated.py")],
                           cwd=TOOLKIT, env=env, check=True)
            subprocess.run([str(PYTHON), str(PROJECT / "supplement.py")],
                           cwd=TOOLKIT, env=env, check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
