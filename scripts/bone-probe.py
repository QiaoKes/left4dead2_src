"""Summarize isolated SetupBones diagnostics by request source and model."""
import argparse
from collections import Counter, defaultdict
import csv
import json
from pathlib import Path
import re


def summarize(folder):
    run = json.loads((folder / 'run.json').read_text(encoding='utf-8-sig'))
    frequency = int(run['Frequency'])
    log = (folder / 'console.log').read_text(encoding='utf8', errors='replace')
    phases = re.findall(r'(?m)^PERF_PHASE phase=(\d+) qpc=(\d+) frame=(\d+)', log)
    if frequency <= 0 or [p[0] for p in phases] != ['1', '2', '0']:
        raise ValueError('missing or reordered bone benchmark markers')
    (_, start, first), (_, split, second), (_, stop, last) = [
        tuple(map(int, marker)) for marker in phases]
    if not (start < split < stop and first < second < last):
        raise ValueError('invalid phase duration')

    totals = defaultdict(Counter)
    sources = defaultdict(Counter)
    models = defaultdict(Counter)
    names = {}
    seen = set()
    captured = 0
    with (folder / 'bones.csv').open(encoding='utf8', newline='') as f:
        reader = csv.reader(f)
        header = next(reader, [])
        if header != 'qpc frame entity model source mask readable result reset total blend ik matrix'.split():
            raise ValueError('unexpected bone probe schema')
        for row in reader:
            if row[0] == 'model':
                names[row[1]] = row[2]
                continue
            if row[0] == 'end':
                if int(row[1]) != captured or next(reader, None) is not None:
                    raise ValueError('bone record count mismatch')
                break
            stamp, frame, entity, model, source, mask, readable, result, reset, total, blend, ik, matrix = row
            captured += 1
            qpc = int(stamp)
            if not start <= qpc < stop:
                continue
            phase = 'before' if qpc < split else 'horde'
            requested, available = int(mask), int(readable)
            key = (phase, frame, entity, model)
            repeat = result == 'rebuild' and entity != '-1' and key in seen
            if result == 'rebuild' and entity != '-1':
                seen.add(key)
            if result not in ('hit', 'rebuild', 'static', 'contended', 'no_model', 'no_sequence'):
                raise ValueError('unknown bone result')
            total, blend, ik, matrix = map(int, (total, blend, ik, matrix))
            if min(total, blend, ik, matrix) < 0 or blend + ik + matrix > total:
                raise ValueError('invalid bone stage timing')
            bits = requested.bit_count()
            overlap = (requested & available).bit_count()
            for counts in (totals[phase], sources[phase, source], models[phase, model]):
                counts['requests'] += 1
                counts[result] += 1
                if result in ('hit', 'static', 'rebuild'):
                    counts['requestedBits'] += bits
                    counts['overlapBits'] += overlap
                if result == 'rebuild':
                    counts['repeat'] += int(repeat)
                    reason = reset if reset != 'none' else ('extend' if available else 'empty')
                    counts[reason] += 1
                    if repeat:
                        counts['repeatTicks'] += total
                counts['totalTicks'] += total
                counts['blendTicks'] += blend
                counts['ikTicks'] += ik
                counts['matrixTicks'] += matrix
        else:
            raise ValueError('missing bone probe footer')

    def stats(counts, frames):
        result = {k: counts[k] for k in (
            'requests', 'hit', 'rebuild', 'static', 'contended', 'no_model', 'no_sequence',
            'repeat', 'extend', 'empty', 'invalid_or_initial', 'changed', 'rewind')}
        result['maskOverlap'] = round(counts['overlapBits'] / max(1, counts['requestedBits']), 5)
        for field in ('total', 'blend', 'ik', 'matrix', 'repeat'):
            result[field + 'MsPerFrame'] = round(counts[field+'Ticks']*1000/frequency/frames, 6)
        return result

    output = dict(diagnostic=True, captured=captured)
    model_rows = []
    for phase, frames in [('before', second-first), ('horde', last-second)]:
        if not totals[phase]['requests']:
            raise ValueError('empty bone phase')
        output[phase] = dict(frames=frames, **stats(totals[phase], frames),
                             sources={k: stats(v, frames) for (p, k), v in sources.items() if p == phase})
        model_rows.extend(dict(phase=p, modelId=model, name=names.get(model, ''), **stats(v, frames))
                          for (p, model), v in models.items() if p == phase)
    with (folder / 'bone-models.csv').open('w', encoding='utf-8-sig', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(model_rows[0]))
        writer.writeheader()
        writer.writerows(sorted(model_rows, key=lambda r: -r['totalMsPerFrame']))
    (folder / 'bone-analysis.json').write_text(json.dumps(output, indent=2), encoding='utf8')
    return output


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder', type=Path)
    result = summarize(parser.parse_args().folder)
    for phase in ('before', 'horde'):
        data = result[phase]
        print(phase, {k: v for k, v in data.items() if k != 'sources'})
        for name, stats in data['sources'].items():
            print(name, stats['requests'], 'requests', stats['rebuild'], 'rebuilds',
                  stats['hit'], 'hits', stats['repeat'], 'repeated rebuilds')
