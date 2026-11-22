"""Compare discontinuities at 256-frame boundaries in two APU PCM taps.

This measures unusually large boundary steps, not perceptual audio quality.
The recordings must be 48 kHz, signed 16-bit stereo from RECOMP_AUDIO_WAV.
"""
import argparse
from array import array
import json
from pathlib import Path
import sys
import wave


def measure(path, start, seconds):
    with wave.open(str(path), "rb") as stream:
        if (stream.getframerate(), stream.getsampwidth(), stream.getnchannels()) != (48000, 2, 2):
            raise ValueError("Expected 48 kHz signed 16-bit stereo PCM")
        first = round(start * 48000)
        count = round(seconds * 48000)
        if first < 0 or count < 256 or first + count > stream.getnframes():
            raise ValueError("Recording does not contain the requested window")
        stream.setpos(first)
        samples = array("h", stream.readframes(count))
    if sys.byteorder != "little":
        samples.byteswap()
    differences = [max(abs(samples[2*i] - samples[2*i-2]),
                       abs(samples[2*i+1] - samples[2*i-1])) for i in range(1, count)]
    # The tap starts at an EP-period boundary; retain that alignment even
    # when a caller chooses a window that starts partway through a period.
    first_boundary = (256 - first % 256) % 256
    if not first_boundary:
        first_boundary = 256
    boundaries = [i-1 for i in range(first_boundary, count, 256)
                  if i-1 >= 8 and i-1+8 < len(differences)]
    anomalies = 0
    for index in boundaries:
        neighbors = differences[index-8:index] + differences[index+1:index+9]
        local = sum(neighbors) / len(neighbors)
        anomalies += differences[index] > 1000 and differences[index] > 8 * (local + 1)
    return dict(start_s=start, end_s=start+seconds, period_boundaries=len(boundaries),
                anomalous_boundary_jumps=anomalies,
                maximum_boundary_jump=max(differences[i] for i in boundaries),
                maximum_adjacent_sample_jump=max(differences),
                clipped_samples=sum(abs(value) >= 32767 for value in samples))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", type=Path, required=True)
    parser.add_argument("--after", type=Path, required=True)
    parser.add_argument("--before-start", type=float, required=True)
    parser.add_argument("--after-start", type=float, required=True)
    parser.add_argument("--seconds", type=float, default=12)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    result = dict(before=measure(args.before, args.before_start, args.seconds),
                  after=measure(args.after, args.after_start, args.seconds))
    text = json.dumps(result, indent=2) + "\n"
    if args.output:
        args.output.write_text(text, encoding="utf-8")
    print(text, end="")


if __name__ == "__main__":
    main()
