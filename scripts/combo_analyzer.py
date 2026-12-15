"""Join captured, shipped, and statically selected PC shader keys without launching the game."""
import argparse
from collections import Counter, defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
import sys

from shader_audit import ROOT, STD, TABLE, dimensions


# Keep unresolved C++ expressions as wildcards. Even literal restrictions apply only
# to the parsed sites, never to a program selected by an unmodelled caller.
MACRO = re.compile(r'\b(DECLARE|SET)_(STATIC|DYNAMIC)_(VERTEX|PIXEL)_SHADER(_COMBO)?\s*\(\s*(\w+)\s*(?:,\s*([^;]*?))?\)\s*;', re.S)
FAMILY = re.compile(r'\bBEGIN_(?:VS_|INHERITED_)?SHADER(?:_FLAGS)?\s*\(\s*(\w+)', re.I)
ALIAS = re.compile(r'\bDEFINE_FALLBACK_SHADER\s*\(\s*(\w+)\s*,\s*(\w+)', re.I)
COMMENTS = re.compile(r'//[^\n]*|/\*.*?\*/', re.S)
HELPERS = {
    'lightmappedgeneric_dx9_helper': ['lightmappedgeneric', 'worldvertextransition'],
    'vertexlitgeneric_dx9_helper': ['vertexlitgeneric', 'unlitgeneric'],
    'phong_dx9_helper': ['vertexlitgeneric'],
    'flashlight_dx9_helper': ['worldvertextransition', 'lightmappedgeneric'],
    'refract_dx9_helper': ['refract'],
    'eye_refract_helper': ['eyerefract'],
    'lightshafts_helper': ['lightshafts'],
}


def choices(source, name):
    body = COMMENTS.sub(lambda m: '\n'*m[0].count('\n'), source)
    current = {}
    for m in MACRO.finditer(body):
        op, kind, stage, combo, token, value = m.groups()
        key = kind, stage
        if op == 'DECLARE':
            current[key] = dict(program=token.lower(), kind=kind.lower(), source=name,
                                line=body.count('\n', 0, m.start())+1, assignments={}, start=m.start())
        elif key in current:
            site = current[key]
            if combo:
                site['assignments'].setdefault(token.upper(), []).append(' '.join((value or '').split()))
            else:
                del current[key]
                if site['program'] != token.lower():
                    continue
                block = body[site.pop('start'):m.end()]
                site['conditional'] = bool(re.search(r'(?m)^\s*#|\b(?:if|else|switch|for|while)\b', block))
                yield site


def selectors(std):
    sites = defaultdict(list)
    aliases = defaultdict(set)
    digests = {}
    for p in sorted([*std.glob('*.cpp'), *std.glob('*.h')]):
        raw = p.read_bytes()
        body = COMMENTS.sub(lambda m: '\n'*m[0].count('\n'), raw.decode('latin1'))
        families = set(k.lower() for k in FAMILY.findall(body))
        families.update(HELPERS.get(p.stem.lower(), []))
        for a, b in ALIAS.findall(body):
            aliases[b.lower()].add(a.lower())
        if 'DECLARE_' not in body and not families and 'DEFINE_FALLBACK_SHADER' not in body:
            continue
        digests[p.name] = sha256(raw).hexdigest()
        for site in choices(body, p.name):
            site['families'] = sorted(families)
            sites[site['program']].append(site)
    for group in sites.values():
        for site in group:
            families = set(site['families'])
            pending = list(families)
            while pending:
                for alias in aliases.get(pending.pop(), set()) - families:
                    pending.append(alias)
                    families.add(alias)
            site['families'] = sorted(families)
    return sites, digests


def literal(expr):
    expr = expr.strip()
    if expr in ('true', 'false'):
        return int(expr == 'true')
    if re.fullmatch(r'\d+', expr):
        return int(expr)
    return None


def restrictions(sites, dims, kind):
    rules = []
    for site in sites:
        if site['kind'] != kind:
            continue
        known = {}
        if not site['conditional']:
            for key, expressions in site['assignments'].items():
                if key not in dims or dims[key]['kind'] != kind or len(expressions) != 1:
                    continue
                val = literal(expressions[0])
                if val is not None and 0 <= val <= dims[key]['maximum']:
                    known[key] = val
        site['constants'] = known
        rules.append(known)
    return rules or [{}]


def matches(index, dims, branches):
    return any(all(index//dims[k]['weight'] % (dims[k]['maximum']+1) == v
                   for k, v in clause.items()) for clause in branches)


def selected(groups, aliases, dims, sites):
    static = restrictions(sites, dims, 'static')
    dynamic = restrictions(sites, dims, 'dynamic')
    allowed = {}
    for fixed in sorted(groups.keys() | aliases.keys()):
        if not matches(fixed, dims, static):
            continue
        for d in groups[aliases.get(fixed, fixed)]:
            if d not in allowed:
                allowed[d] = matches(d, dims, dynamic)
            if allowed[d]:
                yield fixed, d


def profiles(inventory):
    # Profile frequencies and examples are prioritization hints. Proxies, settings
    # and helper logic may change the branch, so never reject a key from this list.
    summary = defaultdict(dict)

    def add(items, source):
        for name, row in items.items():
            params = row['params']
            profile = tuple(sorted(k for k in params if k in (
                '$detail', '$bumpmap', '$bumpmap2', '$basetexture2', '$envmap',
                '$envmapmask', '$blendmodulatetexture', '$phong', '$selfillum',
                '$ssbump', '$translucent', '$alphatest', '$normalmapalphaenvmapmask')))
            item = summary[row['shader']].setdefault(profile, dict(fields=profile, count=0, flagged=0, sample=source+name))
            item['count'] += 1
            item['flagged'] += int(bool(row['flags']))
    add(inventory['materials'], '')
    for name, scene in inventory['maps'].items():
        add(scene['overrides'], name+'!')
    return {k: sorted(rows.values(), key=lambda x: (-x['count'], x['sample'])) for k, rows in summary.items()}


def material_hints(name, rows, dims):
    """Model the texture-presence gates of lightmappedgeneric_dx9_helper.cpp.
    Groups with proxies, conditional branches or defaults remain in the upper bound.
    """
    if not name.startswith('lightmappedgeneric_'):
        return []
    mask = {k: dims[k] for k in ('BASETEXTURE2', 'DETAILTEXTURE', 'ENVMAPMASK', 'ENVMAP_MASK',
                                 'FANCY_BLENDING', 'BUMPMAP2', 'BUMPMAP', 'DIFFUSEBUMPMAP',
                                 'TANGENTSPACE', 'CUBEMAP') if k in dims and dims[k]['kind'] == 'static'}
    filters = {}
    for row in rows:
        if row['flagged'] == row['count']:
            continue
        fields = set(row['fields'])
        bump = '$bumpmap' in fields
        values = dict(BASETEXTURE2='$basetexture2' in fields, DETAILTEXTURE='$detail' in fields,
                      ENVMAPMASK='$envmapmask' in fields, ENVMAP_MASK='$envmapmask' in fields,
                      FANCY_BLENDING='$blendmodulatetexture' in fields, BUMPMAP2=bump and '$bumpmap2' in fields,
                      BUMPMAP=2 if bump and '$ssbump' in fields and 'ps' in name[-5:] else int(bump),
                      DIFFUSEBUMPMAP=bump, TANGENTSPACE='$envmap' in fields, CUBEMAP='$envmap' in fields)
        pattern = tuple((k, int(values[k])) for k in mask)
        filters.setdefault(pattern, row['sample'])
    return [dict(values=dict(p), sample=example) for p, example in filters.items()]


def analyze(inventory, audit, keys, table, candidates=None, std=STD):
    if inventory.get('schema') != 1 or not inventory.get('materials'):
        raise ValueError('invalid material inventory')
    registration = defaultdict(set)
    for program, fixed, dynamic in re.findall(r'^\s*\{(?:true|false), "(\w+)", (\d+), (\d+),', table.read_text(), re.M):
        registration[program].add((int(fixed), int(dynamic)))
    if not registration or not keys:
        raise ValueError('empty SM5 or VCS table')
    observed = defaultdict(set)
    for name, fixed, dynamic in audit['observed']:
        observed[name].add((fixed, dynamic))
    sites, hashes = selectors(std)
    families = profiles(inventory)
    map_usage = {}
    for path, scene in inventory['maps'].items():
        count = Counter()
        for material in scene['materials']:
            row = scene['overrides'].get(material, inventory['materials'].get(material))
            if row:
                count[row['shader']] += 1
        map_usage[path] = count
    linked = set()
    report, totals = {}, Counter()
    for name in sorted(audit['programs'].keys() | registration.keys() | sites.keys() | observed.keys() | keys.keys()):
        meta = audit['programs'].get(name, {})
        related = sorted({f for site in sites[name] for f in site['families'] if f in families})
        linked.update(related)
        missing = sorted(observed[name]-registration[name])
        affected = {path: sum(count[f] for f in related) for path, count in map_usage.items()}
        row = report[name] = dict(sites=sites[name], materials=related,
                                  referenced_maps={p: n for p, n in affected.items() if n},
                                  registered=len(registration[name]), requested=sorted(observed[name]),
                                  missing_requested=missing, source=meta.get('source'))
        totals['requested'] += len(observed[name])
        totals['missing_requested'] += len(missing)
        if not sites[name]:
            totals['no_selector'] += 1
        if name not in keys:
            row['unsupported'] = meta.get('vcs_warning', meta.get('vcs_error', 'no matching catalog'))
            totals['unsupported'] += 1
            continue
        dims = meta['dimensions']
        if dimensions(std/'fxctmp9'/f'{name}.inc') != dims:
            raise ValueError(f'{name}: outdated .inc audit')
        groups = {int(k): v for k, v in keys[name]['groups'].items()}
        aliases = {int(k): v for k, v in keys[name]['aliases'].items()}
        shipped = sum(len(groups[aliases.get(s, s)]) for s in groups.keys() | aliases.keys())
        if shipped != meta['vcs']['allowed'] or not meta['vcs']['same_layout_size']:
            raise ValueError(f'{name}: catalog disagrees with audit')
        hints = material_hints(name, [r for f in related for r in families[f]], dims)
        selected_count = gaps = covered = 0
        hint_examples = []
        compatible = {}
        example = []
        absent = set(observed[name])
        for fixed, dynamic in selected(groups, aliases, dims, sites[name]):
            selected_count += 1
            absent.discard((fixed, dynamic))
            if (fixed, dynamic) in registration[name]:
                covered += 1
                continue
            gaps += 1
            key = f'{name}:{fixed}:{dynamic}'
            if hints and len(hint_examples) < 10 and fixed not in compatible:
                example_material = next((h['sample'] for h in hints if matches(fixed, dims, [h['values']])), None)
                compatible[fixed] = example_material
                if example_material:
                    hint_examples.append(dict(key=key, sample=example_material))
            if candidates is not None:
                print(key, file=candidates)
            if len(example) < 5:
                example.append(key)
        row.update(shipped=shipped, selected=selected_count, covered=covered, candidate_count=gaps,
                   examples=example, outside_model=sorted(absent), material_hints=hint_examples)
        totals.update(shipped=shipped, selected=selected_count, covered=covered, candidates=gaps,
                      outside_model=len(absent))
    totals['unresolved_references'] = sum(len(m['missing_models']) + len(m['missing_materials'])
                                           for m in inventory['maps'].values())
    return dict(schema=1, totals=totals, profiles=families, programs=report, cpp_sha256=hashes,
                unmapped_families=sorted(set(families)-linked), inventory_errors=inventory['errors'])


if __name__ == '__main__':
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--inventory', type=Path, default=ROOT/'build/shader-inventory.json')
    cli.add_argument('--audit', type=Path, default=ROOT/'build/shader-audit.json')
    cli.add_argument('--keys', type=Path, default=ROOT/'build/vcs-keys.json')
    cli.add_argument('--table', type=Path, default=TABLE)
    cli.add_argument('--out', type=Path, default=ROOT/'build/combo-analysis.json')
    cli.add_argument('--candidates', type=Path)
    cli.add_argument('--strict', action='store_true')
    args = cli.parse_args()
    try:
        from contextlib import nullcontext
        files = [args.inventory, args.audit, args.keys]
        if len({p.resolve() for p in files+[args.table, args.out]+([args.candidates] if args.candidates else [])}) != 5+bool(args.candidates):
            raise ValueError('inputs and outputs must be distinct')
        with args.candidates.open('x', encoding='utf8') if args.candidates else nullcontext() as stream:
            result = analyze(*(json.loads(p.read_text(encoding='utf8')) for p in files), args.table, stream)
        args.out.parent.mkdir(exist_ok=True, parents=True)
        args.out.write_text(json.dumps(result, indent=2, sort_keys=True)+'\n', encoding='utf8')
        print(dict(result['totals']), 'unmapped families', len(result['unmapped_families']))
        if result['totals']['missing_requested'] or args.strict and (
                result['unmapped_families'] or result['inventory_errors'] or any(
                    result['totals'][k] for k in ('unsupported', 'outside_model', 'no_selector', 'candidates', 'unresolved_references'))):
            sys.exit(2)
    except (KeyError, OSError, ValueError, TypeError) as exc:
        sys.exit(str(exc))
