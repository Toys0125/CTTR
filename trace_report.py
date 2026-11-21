"""Summarize the last complete captured renderer frame."""
from pathlib import Path
from collections import Counter
lines = (Path(__file__).parent / 'logs/boot.stderr.log').read_text(errors='replace').splitlines()
starts = [i for i, line in enumerate(lines) if '[FTRACE] frame begins' in line]
if not starts:
    raise SystemExit('No frame trace')
frame = [line for line in lines[starts[-1]:] if '[FTRACE]' in line]
print('Lines:', len(frame), 'complete:', any('end of frame' in line for line in frame))
print('Draw classifications:', dict(Counter(line.split(' prim ')[0] for line in frame if ' prim ' in line)))
for i, line in enumerate(frame):
    if any(word in line for word in ('PRG prim', 'color offset', 'clear ', 'FLIP_', 'P_READ', 'P_WRITE', 'frame')):
        print('\n'.join(frame[i:i + (7 if 'PRG prim' in line else 1)]))
