"""Find isolated flashes in bounded, flip-synchronized framebuffer captures."""
from pathlib import Path
import csv
import sys
import numpy as np
from PIL import Image, ImageDraw

prefix = Path(sys.argv[1] if len(sys.argv) > 1 else "logs/flicker/frame")
with prefix.with_suffix(".csv").open(newline="") as stream:
    rows = list(csv.DictReader(stream))
frames, valid = [], []
for row in rows:
    path = Path(f"{prefix}-{int(row['frame']):05d}.bmp")
    try:
        frame = np.asarray(Image.open(path).convert("RGB"), dtype=np.int16)
    except (FileNotFoundError, OSError):
        continue
    frames.append(frame)
    valid.append(row)
rows = valid
if len(frames) < 3:
    raise SystemExit("Need at least three complete captured frames")
means = np.array([float(row["mean_rgb"]) for row in rows])
deltas = np.array([np.abs(b-a).mean() for a, b in zip(frames, frames[1:])])
isolation = np.minimum(deltas[:-1], deltas[1:])
ranked = np.argsort(isolation)[::-1][:8] + 1
print(f"Frames: {len(frames)}; mean brightness {means.min():.3f}..{means.max():.3f}")
print("Targets:", sorted({(r["va"], r["pitch"]) for r in rows}))
print(f"Adjacent mean RGB delta: median={np.median(deltas):.3f} max={deltas.max():.3f}")
for index in ranked:
    before, after = deltas[index-1], deltas[index]
    print(f"candidate frame={rows[index]['frame']} tick={rows[index]['tick']} "
          f"mean={means[index]:.3f} delta before/after={before:.3f}/{after:.3f} "
          f"black={rows[index]['black_pixels']}")
indices = sorted(set(ranked[:5].tolist() + [int(np.argmin(means))]))
sheet = Image.new("RGB", (960, len(indices)*264), "#202020")
draw = ImageDraw.Draw(sheet)
for row, center in enumerate(indices):
    for column, index in enumerate((max(center-1, 0), center, min(center+1, len(frames)-1))):
        image = Image.fromarray(frames[index].astype(np.uint8)).resize((320,240))
        sheet.paste(image, (column*320,row*264+24))
        draw.text((column*320+6,row*264+5),f"frame {rows[index]['frame']} mean {means[index]:.2f}",fill="white")
output = prefix.parent / "flash-candidates.png"
sheet.save(output)
print("Contact sheet:", output.resolve())
