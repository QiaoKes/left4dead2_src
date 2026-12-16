"""Measure wake-up overshoot outside the game. Windows Python 3.11+."""
import argparse
import csv
import ctypes
from pathlib import Path
import statistics
import time


def sample(seconds, period):
    frequency = ctypes.c_longlong()
    now = ctypes.c_longlong()
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    if not kernel.QueryPerformanceFrequency(ctypes.byref(frequency)):
        raise ctypes.WinError()
    def timestamp():
        if not kernel.QueryPerformanceCounter(ctypes.byref(now)):
            raise ctypes.WinError()
        return now.value
    readings = []
    start = timestamp()
    deadline = start + seconds * frequency.value
    while True:
        before = timestamp()
        if before >= deadline:
            break
        time.sleep(period / 1000)
        after = timestamp()
        readings.append((before, after, frequency.value, period, (after-before)*1000/frequency.value-period))
    return readings


def cadence(records):
    # Cluster adjacent late wakes before looking for repeated gaps. Allow
    # missed wakes, but require three direct observations of the period.
    threshold = statistics.median(x[4] for x in records) + 1.5
    peaks = []
    for _, end, freq, _, delay in records:
        if delay < threshold:
            continue
        t = end / freq
        if not peaks or t - peaks[-1][0] > .06:
            peaks.append((t, delay))
        elif delay > peaks[-1][1]:
            peaks[-1] = (t, delay)
    gaps = [b[0]-a[0] for a,b in zip(peaks, peaks[1:])]
    groups = [[d for d in gaps if abs(d-g) <= .04] for g in gaps if g >= .25]
    best = max(groups, key=len, default=[])
    if len(best) >= 3 and len(best)*2 > len(gaps):
        return round(statistics.median(best), 4), len(best), len(gaps)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('output', type=Path)
    parser.add_argument('--seconds', type=int, choices=range(5, 61), default=20)
    parser.add_argument('--analyze', action='store_true', help='read an existing CSV')
    args = parser.parse_args()
    if args.analyze:
        with args.output.open(newline='') as f:
            records = [tuple(map(float, row.values())) for row in csv.DictReader(f)]
    else:
        with args.output.open('x', newline='') as f:
            records = sample(args.seconds, 2)
            writer = csv.writer(f)
            writer.writerow(['start_qpc', 'end_qpc', 'frequency', 'requested_ms', 'overshoot_ms'])
            writer.writerows(records)
    print('cadence (seconds, matching gaps, gaps)', cadence(records))
    print('samples', len(records), 'median ms', statistics.median(x[4] for x in records))
    print('largest overshoots (QPC seconds, ms)')
    print([(round(x[1]/x[2], 4), round(x[4], 4)) for x in sorted(records, key=lambda x:-x[4])[:12]])
