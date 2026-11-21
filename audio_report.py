"""Report long digital-zero spans in a captured stereo PCM WAV."""
from array import array
from collections import Counter
from pathlib import Path
import argparse
import struct

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('path', nargs='?', default=str(Path(__file__).parent / 'logs/intro-audio.wav'))
args = parser.parse_args()
raw = Path(args.path).read_bytes()
if raw[:4] != b'RIFF' or raw[8:12] != b'WAVE':
    raise ValueError('Not a RIFF WAVE file')
offset = 12
rate = channels = None
while offset + 8 <= len(raw):
    tag, size = struct.unpack_from('<4sI', raw, offset)
    start = offset + 8
    if tag == b'fmt ':
        fmt, channels, rate, _, _, bits = struct.unpack_from('<HHIIHH', raw, start)
        if (fmt, channels, bits) != (1, 2, 16):
            raise ValueError('Expected PCM stereo signed 16-bit')
    if tag == b'data':
        # An active capture may not have finalized its size field yet.
        samples = array('h', raw[start:start + size] if size else raw[start:])
        break
    offset = start + size + (size & 1)
else:
    raise ValueError('Missing data chunk')
spans, begin = [], None
for frame in range(len(samples) // 2):
    zero = samples[frame * 2] == samples[frame * 2 + 1] == 0
    if zero and begin is None:
        begin = frame
    elif not zero and begin is not None:
        if frame - begin >= 256:
            spans.append((begin, frame - begin))
        begin = None
print(f'{len(samples) // 2 / rate:.3f}s, peak={max(map(abs, samples), default=0)}, zero spans >=256 frames={len(spans)}')
print('Lengths:', dict(Counter(length for _, length in spans).most_common(12)))
print('First spans (seconds, frames):', [(round(start / rate, 3), length) for start, length in spans[:20]])
