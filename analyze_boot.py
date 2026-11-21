"""Print a bounded digest of the latest native boot log."""
from collections import Counter, defaultdict
from pathlib import Path
import re

project = Path(__file__).resolve().parent
needles = ["sub_00032730", "sub_00136570", "sub_00136720", "sub_00136840",
           "Failed to resolve", "PsCreateSystemThreadEx", "[OHCI", "[CRASH]",
           "ICALL rejected target", "[WATCHDOG]", "[BOOT]"]
counts = Counter()
samples = defaultdict(list)
targets = set()
with (project / "logs/boot.stderr.log").open(encoding="utf-8", errors="replace") as stream:
    for line in stream:
        match = re.search(r"Failed to resolve VA (0x[0-9A-Fa-f]+)", line)
        if match:
            targets.add(match.group(1))
        for needle in needles:
            if needle in line:
                counts[needle] += 1
                if len(samples[needle]) < 8:
                    samples[needle].append(line.rstrip())
print("Unresolved runtime targets:", sorted(targets))
for needle, lines in samples.items():
    print(f"\n{needle}: {counts[needle]} occurrences")
    print("\n".join(lines))
