"""Resolve isolated x64 samples against the original Release DLLs and PDBs."""
from bisect import bisect_right
from collections import Counter, defaultdict
import csv
import ctypes as c
import hashlib
import json
import math
import re
from pathlib import Path
import sys


def read(path):
    with path.open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))


def resolve(images, addresses, root, hashes):
    dbg = c.WinDLL('dbghelp')
    h = c.c_void_p(-1)
    # Undecorate, require matching symbols, no prompts, no server.
    dbg.SymSetOptions(0x2 | 0x400 | 0x80000 | 0x200)
    if not dbg.SymInitializeW(h, str(root.resolve()), False):
        raise OSError('SymInitializeW')
    bases = sorted(images)
    loaded = set()
    names = {}
    dbg.SymLoadModuleExW.restype = c.c_uint64
    try:
        for pc in sorted(addresses):
            pos = bisect_right(bases, pc) - 1
            base = bases[pos]
            end, name = images[base]
            if pos < 0 or pc >= end:
                names[pc] = '[unknown]'
                continue
            names[pc] = name
            if name not in hashes or Path(name).name != name or not name.endswith('.dll'):
                continue
            if base not in loaded:
                dll = root / name
                if hashlib.sha256(dll.read_bytes()).hexdigest() != hashes[name]:
                    raise ValueError('changed binary ' + name)
                if not dbg.SymLoadModuleExW(h, None, str(dll.resolve()), None, c.c_uint64(base),
                                            end-base, None, 0):
                    raise ValueError('symbol load failed ' + name)
                loaded.add(base)
            # SYMBOL_INFO x64 has an 88-byte header with Name at offset 84.
            buf = c.create_string_buffer(88 + 2048)
            c.c_ulong.from_buffer(buf).value = 88
            c.c_ulong.from_buffer(buf, 80).value = 2048
            if dbg.SymFromAddr(h, c.c_uint64(pc), None, buf):
                names[pc] += '!' + c.string_at(c.addressof(buf)+84).decode('utf8','replace')
        return names
    finally:
        dbg.SymCleanup(h)


def windows(rows):
    intervals = [(int(a['qpc']), int(b['qpc']), int(b['phase']), a['tick'] != b['tick'])
                 for a,b in zip(rows, rows[1:]) if a['phase'] == b['phase']
                 and int(b['frame']) == int(a['frame']) + 1 and int(b['qpc']) > int(a['qpc'])]
    horde = [r for r in intervals if r[2] == 2]
    slow = sorted(horde, key=lambda r: r[0]-r[1])[:math.ceil(len(horde)/100)]
    return intervals, {r[0] for r in slow}


def yard_windows(folder):
    from behavior_audit import yard
    text = (folder/'console.log').read_text(errors='replace')
    if yard(text)['status'] != 'actions_observed':
        raise ValueError('missing combat evidence')
    focus = re.findall(r'^PERF_FOCUS (.*)', text.split('YD_STILL')[-1].split('YD_END')[0], re.M)
    if not focus or any('active=1 foreground=1 minimized=0 waits=0 ' not in line for line in focus):
        raise ValueError('unfocused yard capture')
    if not re.search(r'^exit 0 ', (folder/'meta.txt').read_text(), re.M):
        raise ValueError('game exit')
    marks = json.loads((folder/'marks.json').read_text())
    return yard_intervals(read(folder/'detail.csv'), marks)


def yard_intervals(rows, marks):
    # Exclude spawn, turn and stationary periods from both the reference and the tail.
    return windows([r for r in rows if (
        r['phase'] == '1' and marks['YD_MOVE'] <= int(r['qpc']) < marks['YD_TURN'] or
        r['phase'] == '2' and marks['YD_FIGHT'] <= int(r['qpc']) < marks['YD_END'])])


def report(folder, root, yard_mode=False):
    if yard_mode:
        spans, slow = yard_windows(folder)
        if {s[2] for s in spans} != {1, 2}:
            raise ValueError('missing yard intervals')
        freq = int((folder/'frequency.txt').read_text().strip())
    else:
        spans, slow, freq = scenario_windows(folder)
    write_report(folder, root, spans, slow, freq)


def scenario_windows(folder):
    run = json.loads((folder/'run.json').read_text(encoding='utf-8-sig'))
    summary = json.loads((folder/'summary.json').read_text(encoding='utf-8-sig'))
    if run['LostEvents'] or run['GameExit'] or summary['LostFocusPolls'] or summary['EngineFocusLosses'] or not summary['CameraAligned']:
        raise ValueError('incomplete or unfocused capture')
    spans, slow = windows(read(folder/'host-detail.csv'))
    return spans, slow, run['Frequency']


def write_report(folder, root, spans, slow, freq):
    images, raw, addresses = {}, [], set()
    with (folder/'stacks.csv').open(encoding='utf8') as f:
        reader = csv.reader(f)
        _, main, count, errors = next(reader)
        for row in reader:
            if row[0] == 'image':
                images[int(row[1])] = int(row[2]), row[3].lower()
                continue
            stack = list(map(int,row[3:]))
            raw.append((int(row[0]), row[1], stack))
            addresses.update(stack)
    if not raw or len(raw) != int(count) or len(raw) >= 160000:
        raise ValueError('missing or truncated samples')
    hashes = {Path(r['Path']).name.lower():r['Hash'].lower() for r in read(folder/'hashes.csv')}
    names = resolve(images, addresses, root, hashes)
    starts = [s[0] for s in spans]
    groups, tids = defaultdict(Counter), Counter()
    events = []
    for qpc, tid, stack in raw:
        i = bisect_right(starts,qpc)-1
        if i < 0 or qpc >= spans[i][1]:
            continue
        start, stop, phase, tick = spans[i]
        path = tuple(names[x] for x in reversed(stack))
        if phase == 1:
            if tid == main:
                groups['beforeMain'][path] += 1
            groups['before'][path] += 1
            continue
        if phase != 2:
            continue
        tids[tid] += 1
        groups['horde'][path] += 1
        groups['main' if tid == main else 'workers'][path] += 1
        if tid == main:
            groups['tick' if tick else 'noTick'][path] += 1
        if start in slow:
            groups['slow'][path] += 1
            if tid == main:
                groups['slowMain'][path] += 1
        modules = {n.split('!')[0] for n in path}
        if any('CPlaybackJob::DoExecute' in fn for fn in path):
            groups['playback'][path] += 1
        if 'server.dll' in modules:
            groups['server'][path] += 1
        if modules.intersection({'materialsystem.dll','studiorender.dll','shaderapidx11.dll'}):
            groups['render'][path] += 1
        events.append((round((qpc-starts[0])*1000/freq,2),tid,path[-1],start in slow))
    output = dict(main=main, errors=int(errors), threads=tids, groups={}, events=events)
    with (folder/'functions.csv').open('w',encoding='utf-8-sig',newline='') as f:
        out = csv.writer(f)
        out.writerow(['group','function','inclusive','leaf','samples','share_pct'])
        for key, paths in groups.items():
            total = sum(paths.values())
            inclusive, leaf = Counter(), Counter()
            for path,n in paths.items():
                leaf[path[-1]] += n
                for fn in set(path):
                    inclusive[fn] += n
            for fn,n in inclusive.most_common():
                out.writerow([key,fn,n,leaf[fn],total,round(n*100/total,3)])
            output['groups'][key] = list(paths.items())
            print(key,total,leaf.most_common(3))
    data = json.dumps(output,ensure_ascii=False,separators=(',',':')).replace('<',r'\u003c')
    page = Path(__file__).with_name('stacks.html').read_text(encoding='utf8')
    (folder/'stacks.html').write_text(page.replace('/*DATA*/',data),encoding='utf8')


if __name__ == '__main__':
    report(Path(sys.argv[1]), Path(sys.argv[2]), '--yard' in sys.argv[3:])
