"""Test-only: press Start once when GPU counters identify the title scene.

Uses the existing controller test file; never selects a save or starts play.
Run with play.ps1 -TestInput -GpuRaster. Native UI still verifies the result.
"""
from pathlib import Path
import re
import time

root = Path(__file__).parent
log = root / "logs/boot.stderr.log"
pad = root / "logs/pad-live.txt"
deadline = time.monotonic() + 150
offset = 0
print("Waiting for title-scene draw counters", flush=True)
while time.monotonic() < deadline:
    try:
        with log.open(errors="replace") as stream:
            stream.seek(offset)
            lines = stream.readlines()
            offset = stream.tell()
    except FileNotFoundError:
        lines = []
    for line in lines:
        match = re.search(r"hardware_batches/frame=([0-9.]+)", line)
        if match and float(match[1]) >= 40:
            with pad.open("a") as stream:
                stream.write("start:700\n")
            print("Sent one Start press:", line.strip(), flush=True)
            raise SystemExit(0)
    time.sleep(0.5)
raise SystemExit("Title scene did not appear within the test timeout")
