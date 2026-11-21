"""Benchmark a stationary CTTR scene using RECOMP_RENDER_DIAG runtime controls.

Launch with mode.txt, commands.txt and status.json under build/performance.
The mode file switches existing rendering, without changing camera/settings.
Run while standing still; --pair compares reference to optimized. Default runs
capture-only and indexed intermediate paths as well. Timings exclude warmup.
Bits8/16 select reference expanded/full-attribute vertices; bit32 reproduces
the former continuously-published screenshot path. Bit64 disables decoded
geometry reuse; bit128 disables immutable GPU geometry buffers. Mode0 is production.
Use --session phase4 --geometry to compare the geometry caches, or
--session phase4 --sustain 60 for a longer production run.
"""
from pathlib import Path
import argparse, json, re, statistics, time

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--pair', action='store_true')
parser.add_argument('--geometry', action='store_true')
parser.add_argument('--session', default='')
parser.add_argument('--sustain', type=int, default=0)
args = parser.parse_args()

root = Path(__file__).resolve().parents[1] / "build" / "performance"
log = root / 'park2.stderr.log'
mode_file = root / 'mode.txt'
status_file = root / 'status.json'
if args.session:
    log = root / (args.session + '.stderr.log')
    status_file = root / (args.session + '-status.json')
results = []
modes = [(56, 'Reference: original capture and geometry'),
         (24, 'Capture fix only'), (16, 'Capture fix + indexed vertices'),
         (0, 'Production renderer')]
result_name = 'benchmark-modes.json'
if args.pair:
    modes = [modes[0], modes[-1]]
    result_name = 'benchmark-heavy-pair.json'
if args.geometry:
    modes = [(64, 'Decoded geometry cache disabled'),
             (128, 'Decoded cache, streaming GPU buffers'), (0, 'Production renderer')]
    result_name = 'benchmark-geometry.json'
if args.sustain:
    if args.sustain < 10:
        parser.error('--sustain must be at least 10 seconds')
    modes = [(0, 'Sustained production renderer')]
    result_name = 'benchmark-sustained.json'
try:
    for mode, label in modes:
        mode_file.write_text(str(mode))
        time.sleep(12)  # compiled shaders and driver queues settle before timing
        start = log.stat().st_size
        first_status = json.loads(status_file.read_text())
        began = time.perf_counter()
        statuses = []
        for sample in range(args.sustain or 25):
            time.sleep(1)
            try:
                statuses.append(json.loads(status_file.read_text()))
            except (OSError, ValueError):
                pass
        with log.open('r', errors='replace') as stream:
            stream.seek(start)
            lines = stream.read().splitlines()
        rows = []
        for line in lines:
            if line.startswith('[GPU PERF]'):
                rows.append({key: float(value) for key, value in re.findall(r'([a-z_/]+)=([0-9.]+)', line)})
            elif line.startswith('[GPU COST]') and rows:
                rows[-1]['cost'] = {key: float(value) for key, value in re.findall(r'([a-z_/]+)=([0-9.]+)', line)}
        rows = [row for row in rows if 'cost' in row]
        if not rows or not statuses or statuses[-1]['frame'] <= first_status['frame']:
            raise RuntimeError('No live presentation samples; check the game log and TAS status paths')
        result = dict(mode=mode, label=label, windows=rows,
                      median_fps=statistics.median(row['fps'] for row in rows),
                      minimum_window_fps=min(row['fps'] for row in rows),
                      batches=statistics.median(row['hardware_batches/frame'] for row in rows),
                      readbacks=statistics.median(row['readbacks/frame'] for row in rows))
        # The legacy guest FPS field follows guest timing and can stick near
        # 64 in an uncapped park. Count actual presented frames over host time.
        elapsed_ms = statuses[-1]['t_ms'] - first_status['t_ms']
        if elapsed_ms <= 0:
            raise RuntimeError('TAS host timestamps did not advance')
        result['sampled_present_fps'] = (statuses[-1]['frame']-first_status['frame']) * 1000 / elapsed_ms
        result['status_samples'] = statuses
        results.append(result)
        (root / result_name).write_text(json.dumps(results, indent=2))
        print(json.dumps({key: value for key, value in result.items() if key not in ('windows','status_samples')}), flush=True)
finally:
    mode_file.write_text('0')
print('Final speedup:', results[-1]['median_fps'] / results[0]['median_fps'], flush=True)
