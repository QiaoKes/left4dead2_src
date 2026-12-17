"""Validate observed actions in the official intro route or archived yard logs."""
import argparse
import json
import math
from pathlib import Path
import re


def segment(text, start, end):
    marks = re.findall(r'^(?:' + start + '|' + end + r')\s*$', text, re.M)
    if [m.strip() for m in marks] != [start, end]:
        raise ValueError('missing or repeated route markers')
    return text.split(marks[0], 1)[1].split(marks[1], 1)[0]


def yard(text):
    part = segment(text, 'YD_FIGHT', 'YD_END')
    y = [float(x) for x in re.findall(r'^setpos [-.\d]+ ([-.\d]+) ', part, re.M)]
    alive = [int(x) for x in re.findall(r'^PERF_LOAD .*?alive=(\d+)', part, re.M)]
    if len(y) != 6 or not alive or not re.search(r'^FIELD spawn=150\s*$', text, re.M):
        raise ValueError('incomplete yard sample')
    span = [max(y[i:i+3])-min(y[i:i+3]) for i in (0, 3)]
    if 'YDWEAPON' in text:
        samples = [dict(re.findall(r'(\w+)=(\S+)', line))
                   for line in part.splitlines() if line.startswith('YDWEAPON ')]
        if len(samples) != 2 or min(span) < 200:
            raise ValueError('missing weapon sample or insufficient yard movement')
        first, last = samples
        ticks, shots, hits = (int(last[k])-int(first[k]) for k in ('tick', 'shots', 'hits'))
        # The isolated rifle route uses sv_infinite_ammo. Its clip stays full.
        # A held trigger produces ~92 shots in 8 s. Reject intermittent fire
        # and samples where the horde never appeared before the first shot.
        initial = re.findall(r'^PERF_LOAD .*?alive=(\d+)', text.split('YD_FIGHT', 1)[0], re.M)
        if (any(s['weapon'] != 'weapon_rifle' or int(s['clip']) <= 0 for s in samples)
                or abs(ticks-240) > 5 or abs(shots-92) > 3 or hits <= 0
                or not initial or int(initial[-1]) != 150):
            raise ValueError('unexpected yard weapon, duration or combat counters')
        return dict(status='actions_observed', spans=span, finalAlive=alive[-1],
                    ticks=ticks, shots=shots, hits=hits, clips=[int(s['clip']) for s in samples])
    # Historic logs lack a host weapon counter. Casualties alone cannot prove fire.
    return dict(status='reject' if min(span) < 200 else 'movement_only',
                spans=span, finalAlive=alive[-1])


def combat(text):
    part = segment(text, 'BE_COMBAT', 'BE_COMBAT_END')
    points = [dict(re.findall(r'(\w+)=([^\s]+)', line))
              for line in part.splitlines() if line.startswith('BE_POINT ')]
    events = [dict(re.findall(r'(\w+)=([^\s]+)', line))
              for line in part.splitlines() if line.startswith('BE_EVENT ')]
    if len(points) != 18 or any(p['weapon'] != 'weapon_pistol' for p in points):
        raise ValueError('incomplete combat route or changed weapon')
    ticks = [int(p['tick']) for p in points]
    clips = [int(p['clip']) for p in points]
    shots = [int(e['tick']) for e in events if e['name'] == 'fire' and e['host'] == '1']
    if clips != [12, 8, 4, 0, 15] + [11, 7, 3, 15]*3 + [15] or len(shots) != 48:
        raise ValueError('unexpected shot count or reload sequence')
    for i, (a, b) in enumerate(zip(ticks, ticks[1:])):
        delta = 540 if i == 16 else (90 if i % 4 == 3 else 60)
        if abs(b-a-delta) > 3:
            raise ValueError('unexpected combat tick cadence')
        if i < 16 and i % 4 != 3:
            offset = (i//4)*12 + (i%4)*4
            if any(abs(t-a-j*15) > 4 for j, t in enumerate(shots[offset:offset+4])):
                raise ValueError('mistimed combat shots')
    hits = [int(e['dmg']) for e in events if e['name'] == 'hit' and e['byhost'] == '1']
    team = [int(e['dmg']) for e in events if e['name'] == 'teamhit' and e['byhost'] == '0']
    hurt = [int(e['dmg']) for e in events if e['name'] == 'hurt' and e['host'] == '1']
    special_hits = [int(e['dmg']) for e in events if e['name'] == 'hurt'
                    and e['byhost'] == '1' and 1 <= int(e['class']) <= 8]
    special = [int(e['class']) for e in events if e['name'] == 'spawn' and 1 <= int(e['class']) <= 8]
    pos = [(float(p['x']), float(p['y'])) for p in points]
    if not all(math.isfinite(v) for xy in pos for v in xy) or max(math.dist(pos[0], xy) for xy in pos) < 200:
        raise ValueError('insufficient combat movement')
    return dict(shots=len(shots), commonHitAmounts=hits, hostHurt=hurt, specialSpawns=special,
                hostSpecialHitAmounts=special_hits, teamCommonHits=len(team),
                hostDamageDealtObserved=any(x > 0 for x in hits+special_hits),
                panicEvents=sum(e['name'] == 'panic' for e in events),
                peakCommon=max(int(p['common']) for p in points))


def official(text):
    part = segment(text, 'BE_BEGIN', 'BE_END')
    if ('AN ERROR HAS OCCUR' in text or not re.search(r'^map\s+: c2m1_highway\b', text, re.M)
            or '"z_difficulty" = "Normal"' not in text):
        raise ValueError('script error or incorrect map')
    points = [dict(re.findall(r'(\w+)=([^\s]+)', line))
              for line in part.splitlines() if line.startswith('BE_POINT ')]
    if len(points) != 7:
        raise ValueError('expected seven samples')
    ticks = [int(p['tick'])-int(points[0]['tick']) for p in points]
    if any(abs(x-y) > 3 for x, y in zip(ticks, (0, 60, 90, 120, 150, 210, 270))):
        raise ValueError('unexpected tick cadence')
    pos = [(float(p['x']), float(p['y'])) for p in points]
    distance = math.dist(pos[0], pos[5])
    if not all(math.isfinite(v) for xy in pos for v in xy) or distance < 200:
        raise ValueError('insufficient movement')
    shots = [int(t)-int(points[0]['tick']) for t in
             re.findall(r'^BE_EVENT tick=(\d+) name=fire host=1\b', part, re.M)]
    clips = [int(p['clip']) for p in points]
    if any(p['weapon'] != 'weapon_pistol' for p in points) or clips != [15,15,14,13,12,12,12]:
        raise ValueError('unexpected weapon or ammunition')
    if len(shots) != 3 or any(abs(t-goal) > 5 for t, goal in zip(shots, (60,90,120))):
        raise ValueError('missing or mistimed fire')
    exits = [int(t)-int(points[0]['tick']) for t in
             re.findall(r'^BE_EVENT tick=(\d+) name=leave host=1\b', part, re.M)]
    if len(exits) != 1 or not 0 <= exits[0] <= ticks[-1]:
        raise ValueError('missing or ambiguous host exit')
    return dict(status='actions_observed', ticks=ticks, shots=shots, distance=distance, exitTick=exits[0],
                clips=clips, common=[int(p['common']) for p in points],
                events=re.findall(r'^BE_EVENT .*?name=(\w+)', part, re.M))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--yard', action='store_true')
    parser.add_argument('--combat', action='store_true', help='require the extended highway route')
    parser.add_argument('logs', type=Path, nargs='+')
    args = parser.parse_args()
    failed = False
    for path in args.logs:
        try:
            text = path.read_text(errors='replace')
            result = (yard if args.yard else official)(text)
            if args.combat:
                if args.yard:
                    raise ValueError('combat requires the highway route')
                result['combat'] = combat(text)
        except (ValueError, KeyError, OSError) as exc:
            result = dict(status='reject', reason=str(exc))
        print(path, json.dumps(result, allow_nan=False))
        failed |= result['status'] == 'reject'
    raise SystemExit(int(failed))
