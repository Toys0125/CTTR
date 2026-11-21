"""Bounded runtime audio, input, and rendering status."""
from collections import deque
from pathlib import Path
import re

log = Path(__file__).resolve().parent / "logs/boot.stderr.log"
tags = ["PAD:", "[KEY]", "[INPUT]", "[AUDIO-HOST]", "[APU-RING]", "[CRASH]", "[WATCHDOG]", "[GPU] draws"]
recent = {tag: deque(maxlen=3) for tag in tags}
targets = set()
with log.open(encoding="utf-8", errors="replace") as stream:
    for line in stream:
        targets.update(re.findall(r"Failed to resolve VA (0x[0-9A-Fa-f]+)", line))
        for tag in tags:
            if tag in line:
                recent[tag].append(line.strip())
print("Unresolved targets:", sorted(targets))
for tag, lines in recent.items():
    if lines:
        print("\n" + tag)
        print("\n".join(lines))
