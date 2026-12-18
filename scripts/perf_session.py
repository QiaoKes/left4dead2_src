"""Read one tier0 stream, preserving producer identity and file resolution."""
from bisect import bisect_right
from collections import Counter
import csv
import math
import re

FIELD = re.compile(r'(\w+)=(\S+)')
TEXT = {'status', 'kind', 'name', 'op', 'largest_name', 'reason', 'vm'}


def scalar(value):
    try:
        return int(value)
    except ValueError:
        try:
            result = float(value)
        except ValueError:
            return value
        if not math.isfinite(result):
            raise ValueError('non-finite event value')
        return result


def records(lines, pid=None):
    header = footer = None
    count = 0
    for line in lines:
        tag, _, body = line.rstrip('\r\n').partition(' ')
        if not tag.startswith('PERF_') or footer:
            raise ValueError('unexpected data in event stream')
        kind = tag[5:]
        if kind == 'ASSET':
            path, tail = body.rsplit(' tid=', 1)
            request, resolved = path.split('\tresolved=', 1)
            row = dict(request=request.removeprefix('request='), resolved=resolved)
            body = 'tid=' + tail
        else:
            row = {}
        row.update((k, v if k in TEXT else scalar(v)) for k, v in FIELD.findall(body))
        if kind == 'SESSION':
            if header or count or row['version'] != 1 or (pid is not None and row['pid'] != pid):
                raise ValueError('incompatible trace session')
            header = row
        elif kind == 'END_SESSION':
            footer = row
        else:
            if not header or not row.get('tid') or not row.get('event_qpc'):
                raise ValueError(f'incomplete {kind} event')
            count += 1
            yield kind, row
    if not header or not footer or footer['written'] != count or footer['dropped']:
        raise ValueError(f'incomplete or lossy trace: read {count}, footer {footer}')


def save_csv(path, rows):
    with path.open('w', encoding='utf-8', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=list(dict.fromkeys(k for r in rows for k in r)))
        writer.writeheader()
        writer.writerows(rows)


def texture_key(name):
    return name.casefold().replace('\\', '/').removeprefix('materials/').removesuffix('.vtf').replace(' ', '_').replace('=', '_')


class Ledger:
    def __init__(self):
        self.assets = {}
        self.live = {}
        self.items = {}
        self.changes = []
        self.repeat = Counter()
        self.generation = 0
        self.unknown = 0

    def accept(self, kind, event):
        if kind == 'ASSET':
            if event['request'].lower().endswith('.vtf'):
                self.assets[texture_key(event['request'])] = event['resolved']
        elif kind == 'MAP':
            self.generation = event['generation']
            self.changes.append(dict(event, inherited=len(self.live),
                                     inherited_bytes=sum(v['bytes'] for v in self.live.values())))
        elif kind == 'RESOURCE':
            key = event['id']
            if event['op'] == 'create':
                if key in self.items:
                    raise ValueError('duplicate live resource')
                name = event['name']
                source = self.assets.get(texture_key(name), '') if event['kind'] == 'texture' else ''
                if source:
                    self.repeat[source] += 1
                item = dict(id=key, name=name, kind=event['kind'], source=source,
                            generation=self.generation, created=event['frame'], bytes=event['bytes'],
                            uploads=0, uploaded_bytes=0, released='', survived_to='')
                self.items[key] = item
                self.live[key] = item
            elif key not in self.items or (event['op'] == 'release' and key not in self.live):
                self.unknown += 1
            elif event['op'] == 'release':
                item = self.live.pop(key)
                item['released'] = event['frame']
                if item['generation'] != self.generation:
                    item['survived_to'] = self.generation
            elif event['op'] == 'upload':
                self.items[key]['uploads'] += event.get('count',1)
                self.items[key]['uploaded_bytes'] += event['bytes']
            else:
                raise ValueError('invalid resource event')

    def write(self, out):
        for item in self.live.values():
            if item['generation'] != self.generation:
                item['survived_to'] = self.generation
        save_csv(out/'resources.csv', self.items.values())
        save_csv(out/'map-transitions.csv', self.changes)
        save_csv(out/'recreated.csv', [dict(source=k, creates=n) for k,n in self.repeat.most_common() if n>1])
        return dict(Created=len(self.items), LiveAtEnd=len(self.live), Unmatched=self.unknown,
                    Mapped=sum(bool(x['source']) for x in self.items.values()), Maps=len(self.changes))


def timeline(host, events, out):
    # Attribute elapsed work by overlap, never by equality of client and server frame counters.
    starts = [r['begin_qpc'] for r in host]
    pending = {}
    threads = Counter()
    spans = []
    for kind, event in sorted(events, key=lambda pair: pair[1]['event_qpc']):
        when = event['event_qpc']
        threads[event['tid']] += 1
        if kind == 'ENQUEUE':
            pending[event['job']] = when
            continue
        if kind in ('TASK','WAIT'):
            start, end = event['begin_qpc'], event['end_qpc']
            if end < start:
                raise ValueError('invalid task interval')
            span = dict(event, type=kind)
            if kind == 'TASK':
                queued = pending.pop(event['job'], None)
                if queued is not None and queued <= start:
                    span['queue_ticks'] = start-queued
            spans.append(span)
            i = max(0, bisect_right(starts, start)-1)
            key = kind.lower()+'_thread_ms'
            while i < len(host) and starts[i] < end:
                h = host[i]
                overlap = min(h['qpc'],end) - max(starts[i],start)
                if overlap > 0:
                    h[key] = h.get(key,0) + overlap*1000/h['frequency']
                i += 1
            continue
        i = bisect_right(starts, when)-1
        if i < 0 or when > host[i]['qpc']:
            continue
        h = host[i]
        prefix = kind.lower()+'_'
        for k,v in event.items():
            if k.endswith(('_ms','_n')) and isinstance(v,(int,float)):
                h[prefix+k] = h.get(prefix+k,0) + v
    save_csv(out/'thread-spans.csv', spans)
    return len(threads)


def quantiles(rows):
    result = {}
    for key in sorted({k for row in rows for k in row if k.endswith('_ms')}):
        sample = sorted(row[key] for row in rows if key in row)
        result[key] = {f'p{pct}': sample[math.ceil(len(sample)*pct/100)-1] for pct in (50,95,99)}
        result[key]['samples'] = len(sample)
    return result
