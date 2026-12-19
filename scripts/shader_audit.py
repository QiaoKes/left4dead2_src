"""Offline audit of PC shader keys. Never execute SKIP expressions or shader source."""
import argparse
import ast
from collections import Counter, defaultdict
from functools import lru_cache
import hashlib
import json
import math
import operator
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
STD = ROOT / 'src/materialsystem/stdshaders'
TABLE = ROOT / 'build/profiles/dev/.gens/dx11_sm5/windows/x64/release/native_sm5_table.h'


def source_map():
    sources = {}
    for spec in ('20b', '20b_new', '30'):
        path = STD / ('stdshader_dx9_' + spec + '.txt')
        for raw in path.read_text('latin1').splitlines():
            item = raw.partition('//')[0].strip().lower()
            match = re.fullmatch(r'(\w+_(?:ps|vs))(20b|2x|20|30|xx)\.fxc', item)
            if match:
                base, model = match.groups()
                for target in (['30'] if spec == '30' else
                               ['20', '20b'] if model == '2x' else
                               ['20'] if model == 'xx' else [model]):
                    sources[base + target] = STD / item
    return sources


def dimensions(inc):
    """Require both GetIndex formulae and verify mixed radix in DX9 storage order."""
    source = inc.read_text('latin1')
    ranges = {k: (int(a), int(b)) for k, a, b in
              re.findall(r'\{\s*"(\w+)",\s*(-?\d+),\s*(-?\d+)\s*\}', source)}
    returns = re.findall(r'\breturn\s+([^;]+);', source)
    if len(returns) != 2:
        raise ValueError('unrecognized GetIndex')
    result, stride = {}, 1
    for part, expr in zip(('dynamic', 'static'), reversed(returns)):
        term = r'\(\s*(\d+)\s*\*\s*m_n(\w+)\s*\)\s*\+\s*'
        if re.sub(term, '', expr).strip() != '0':
            raise ValueError('unrecognized expression')
        for weight, name in re.findall(term, expr):
            lo, hi = ranges[name]
            if name in result or int(weight) != stride or lo != 0 or hi < lo:
                raise ValueError('non-canonical radix: ' + name)
            result[name] = dict(kind=part, weight=stride, minimum=lo, maximum=hi)
            stride *= hi + 1
    if result.keys() != ranges.keys():
        raise ValueError('dimension mismatch')
    return result


def decode(dims, fixed, dynamic):
    keys = dict(static=fixed, dynamic=dynamic)
    values = {}
    for name, dim in reversed(list(dims.items())):
        values[name], keys[dim['kind']] = divmod(keys[dim['kind']], dim['weight'])
        if values[name] > dim['maximum'] or values[name] < 0:
            raise ValueError('out of bounds: ' + name)
    if any(keys.values()):
        raise ValueError('misaligned key')
    return values


OPS = {ast.Eq: operator.eq, ast.NotEq: operator.ne, ast.Lt: operator.lt,
       ast.Gt: operator.gt, ast.LtE: operator.le, ast.GtE: operator.ge,
       ast.Add: operator.add, ast.Sub: operator.sub, ast.Mult: operator.mul}


def reduce_expr(op, args):
    if op in (ast.And, ast.Or):
        stop = int(op == ast.Or)
        if any(isinstance(a, int) and bool(a) == stop for a in args):
            return stop
        args = tuple(a for a in args if not isinstance(a, int))
        if not args:
            return 1 - stop
        if len(args) == 1:
            return args[0]
    elif all(isinstance(a, int) for a in args):
        if op is ast.Not:
            return int(not args[0])
        return int(OPS[op](*args))
    return (op, args)


def parse_skip(raw, dims):
    # Source compiler SKIP uses Perl-style scalar names and "defined".
    raw = re.sub(r'\bdefined\s*\(\s*\$(\w+)\s*\)',
                 lambda m: str(int(m[1] in dims)), raw)
    raw = re.sub(r'\bdefined\s+\$(\w+)', lambda m: str(int(m[1] in dims)), raw)
    raw = re.sub(r'\$(\w+)', r'v_\1', raw).replace('&&', ' and ').replace('||', ' or ')
    raw = re.sub(r'!(?!=)', ' not ', raw)

    def visit(node):
        if isinstance(node, ast.Name) and node.id.startswith('v_'):
            return node.id[2:]
        if isinstance(node, ast.Constant) and type(node.value) is int:
            return node.value
        if isinstance(node, ast.BoolOp):
            return reduce_expr(type(node.op), tuple(map(visit, node.values)))
        if isinstance(node, ast.UnaryOp) and isinstance(node.op, ast.Not):
            return reduce_expr(ast.Not, (visit(node.operand),))
        if isinstance(node, ast.Compare) and len(node.ops) == 1 and type(node.ops[0]) in OPS:
            return reduce_expr(type(node.ops[0]), (visit(node.left), visit(node.comparators[0])))
        if isinstance(node, ast.BinOp) and type(node.op) in OPS:
            return reduce_expr(type(node.op), (visit(node.left), visit(node.right)))
        raise ValueError('unsupported SKIP expression')

    return visit(ast.parse(raw.strip(), mode='eval').body)


def substitute(expr, values):
    if isinstance(expr, str):
        return values.get(expr, expr)
    if isinstance(expr, int):
        return expr
    return reduce_expr(expr[0], tuple(substitute(a, values) for a in expr[1]))


def variables(expr):
    if isinstance(expr, str):
        yield expr
    elif isinstance(expr, tuple):
        for part in expr[1]:
            yield from variables(part)


def count_allowed(dims, rules):
    """Branch on constrained dimensions and memoize identical residual rules."""
    freq = Counter(name for expr in rules for name in variables(expr))
    unknown = set(freq) - set(dims)
    if unknown:
        raise ValueError('undeclared: ' + ','.join(sorted(unknown)))
    order = sorted(dims, key=lambda name: freq[name], reverse=True)

    @lru_cache(None)
    def count(pos, constraints):
        if any(isinstance(c, int) and c for c in constraints):
            return 0
        if not constraints:
            return math.prod(dims[k]['maximum'] + 1 for k in order[pos:])
        if count.cache_info().misses > 100000:
            raise ValueError('enumeration budget')
        key = order[pos]
        total = 0
        for value in range(dims[key]['maximum'] + 1):
            residual = [substitute(c, {key: value}) for c in constraints]
            total += count(pos + 1, tuple(c for c in residual if c != 0))
        return total
    return count(0, tuple(c for c in rules if c != 0))


def inputs(source, profile):
    pending = [source]
    dependencies, skips, problems = {}, [], []
    while pending:
        path = pending.pop()
        if path.name.lower() in dependencies:
            continue
        if not path.is_file():
            problems.append('missing: ' + path.name)
            continue
        data = path.read_bytes()
        dependencies[path.name.lower()] = hashlib.sha256(data).hexdigest()
        for line in data.decode('latin1').splitlines():
            include = re.match(r'\s*#\s*include\s+["<]([^">]+)', line)
            if include:
                child = (path.parent / include[1]).resolve()
                if child.is_relative_to(STD.resolve()):
                    pending.append(child)
                else:
                    problems.append('external include: ' + include[1])
            skip = re.match(r'\s*//\s*SKIP\s*:\s*(.*)', line, re.I)
            if not skip:
                continue
            expression = skip[1].split('//')[0].strip()
            tags = re.findall(r'\[(.*?)\]', expression.lower())
            models = {t for t in tags if re.fullmatch(r'[pv]s\d+\w?', t)}
            if 'xbox' in tags or 'sfm' in tags or (models and profile not in models):
                continue
            if set(tags) - {'pc', '!sfm'} - models:
                problems.append('unknown selector: ' + expression)
                continue
            skips.append(re.sub(r'\[.*?\]', '', expression).strip())
    return dependencies, skips, problems


def analyze(inc, source, entries):
    name = inc.stem.lower()
    item = dict(source=source.name if source else None, problems=[], allowed=None, registered=len(entries),
                invalid=[], excluded=[], skip=[], dependencies={}, covered=None)
    try:
        dims = item['dimensions'] = dimensions(inc)
    except (ValueError, KeyError) as e:
        item['problems'].append(str(e))
        return item
    item['space'] = math.prod(d['maximum'] + 1 for d in dims.values())
    rules, parsed = [], []
    if source:
        item['dependencies'], item['skip'], item['problems'] = inputs(source, name.split('_')[-1])
        for text in item['skip']:
            try:
                rules.append(parse_skip(text, dims))
                parsed.append(text)
            except (ValueError, SyntaxError):
                item['problems'].append('unparsed: ' + text)
    else:
        item['problems'].append('missing source mapping')
    if not item['problems']:
        try:
            absent = set(k for r in rules for k in variables(r)) - dims.keys()
            if absent:
                # Shared includes reference dimensions not defined for every program.
                # Report a projection, not a verified denominator, for those programs.
                item['absent'] = sorted(absent)
                projected = [substitute(r, dict.fromkeys(absent, 0)) for r in rules]
                item['projected_if_absent_zero'] = count_allowed(dims, projected)
            else:
                item['allowed'] = count_allowed(dims, rules)
        except ValueError as e:
            item['problems'].append(str(e))
    for fixed, dynamic in entries:
        try:
            values = decode(dims, fixed, dynamic)
        except ValueError as e:
            item['invalid'].append([fixed, dynamic, str(e)])
            continue
        for rule, raw in zip(rules, parsed):
            verdict = substitute(rule, values)
            if isinstance(verdict, int) and verdict:
                item['excluded'].append([fixed, dynamic])
                item.setdefault('excluded_by_rule', {}).setdefault(raw, []).append([fixed, dynamic])
                break
    if item['allowed'] is not None:
        item['covered'] = len(entries) - len(item['invalid']) - len(item['excluded'])
        item['remaining'] = item['allowed'] - item['covered']
    return item


def explain(programs, identity, sample, vcs_evidence=None):
    key, fixed, dynamic = identity
    result = dict(program=key, fixed=fixed, dynamic=dynamic, first=sample)
    try:
        result['parameters'] = decode(programs[key]['dimensions'], fixed, dynamic)
    except (KeyError, ValueError) as exc:
        result['unresolved'] = str(exc)
    if vcs_evidence and identity in vcs_evidence:
        result['vcs'] = vcs_evidence[identity]
    return result


def trace_evidence(keys, same_layout, fixed, dynamic):
    # The retail alias applies to the static block, never to the dynamic ID.
    canonical = keys['aliases'].get(fixed, fixed)
    return dict(canonical_static=canonical, same_layout_size=same_layout,
                present=dynamic in keys['groups'].get(canonical, ()))


def read_traces(logs, registered):
    observed, missing, failures = set(), {}, {}
    for log in logs:
        with log.open(encoding='utf8', errors='replace') as f:
            for number, line in enumerate(f, 1):
                if not re.search(r'DX11: (submitted|failed) ', line):
                    continue
                for stage, key, fixed, dynamic in re.findall(r'(VS|PS) (\w+)\[(-?\d+),(-?\d+)\]', line):
                    key = key.lower()
                    pair = (int(fixed), int(dynamic))
                    if stage == 'VS' and pair[1] == -1:
                        pair = pair[0], 0
                    observed.add((key, *pair))
                    sample = dict(log=str(log), line=number, text=line.strip())
                    if pair not in registered.get(key, set()):
                        missing.setdefault((key, *pair), sample)
                    if 'DX11: failed ' in line:
                        failures.setdefault((key, *pair), sample)
    if logs and not observed:
        raise ValueError('no DX11 pass trace in logs')
    return observed, missing, failures


def audit(table, logs, vcs=None, catalog=None, approved=None):
    registered = defaultdict(set)
    rows = re.findall(r'^\s*\{(true|false), "(\w+)", (\d+), (\d+), \{(\w+),', table.read_text(), re.M)
    for stage, name, fixed, dynamic, _ in rows:
        if (stage == 'true') != ('_vs' in name[-6:]):
            raise ValueError('wrong stage: ' + name)
        registered[name.lower()].add((int(fixed), int(dynamic)))
    if not rows or len(rows) != sum(map(len, registered.values())):
        raise ValueError('empty table or duplicate keys')
    observed, missing, failures = read_traces(logs, registered)
    evidence = {}
    sources = source_map()
    programs = {}
    for inc in sorted((STD / 'fxctmp9').glob('*.inc')):
        key = inc.stem.lower()
        programs[key] = analyze(inc, sources.get(key), registered.get(key, set()))
    if vcs is not None:
        from shader_vcs import catalog as lookup
        if not vcs.is_dir():
            raise ValueError('expected PC hl2/shaders/fxc directory')
        requested = defaultdict(set)
        for name, fixed, dynamic in observed:
            requested[name].add((fixed, dynamic))
        for name, item in programs.items():
            path = vcs / (name + '.vcs')
            if not path.is_file():
                item['vcs_error'] = 'missing VCS'
                continue
            try:
                info, keys = lookup(path, item['dimensions'], registered.get(name, set()))
            except (KeyError, ValueError, OSError) as e:
                item['vcs_error'] = str(e)
                continue
            item['vcs'] = info
            for fixed, dynamic in requested[name]:
                evidence[name, fixed, dynamic] = trace_evidence(keys, info['same_layout_size'], fixed, dynamic)
            if not info['same_layout_size']:
                item['vcs_warning'] = 'larger VCS static space; numeric match only'
            else:
                if catalog is not None:
                    catalog[name] = keys
                if approved is not None:
                    blocked = {tuple(e[:2]) for e in item['invalid'] + item['excluded'] + info['not_in_vcs']}
                    approved.extend((name, *pair) for pair in sorted(registered.get(name, set()) - blocked))
    conflicts = {(k, *pair) for k, v in programs.items() for pair in v['excluded']}
    summary = dict(projected=sum('projected_if_absent_zero' in v for v in programs.values()),
                   observed_conflicts=len(observed & conflicts), programs=len(programs), known=sum(v['allowed'] is not None for v in programs.values()),
                   registered=len(rows), unique_symbols=len(set(r[4] for r in rows)),
                   invalid=sum(len(v['invalid']) for v in programs.values()),
                   excluded=sum(len(v['excluded']) for v in programs.values()),
                   observed=len(observed), missing=len(missing))
    if vcs is not None:
        proven = [p['vcs'] for p in programs.values() if 'vcs' in p and 'vcs_warning' not in p]
        summary['vcs'] = dict(programs=len(proven), allowed=sum(v['allowed'] for v in proven),
                              covered=sum(v['covered'] for v in proven),
                              not_in_vcs=sum(len(v['not_in_vcs']) for v in proven))
        for k, program in programs.items():
            conflicts.update((k, *pair) for pair in program.get('vcs', {}).get('not_in_vcs', []))
        conflicts.update(k for k, v in evidence.items() if not v['present'])
        summary['observed_conflicts'] = len(observed & conflicts)
        summary['observed_vcs'] = dict(
            verified=sum(v['present'] and v['same_layout_size'] for v in evidence.values()),
            numeric_only=sum(v['present'] and not v['same_layout_size'] for v in evidence.values()),
            absent=sum(not v['present'] for v in evidence.values()), unavailable=len(observed)-len(evidence))
        if approved is not None:
            summary['approved'] = len(approved)
    return dict(summary=summary, programs=programs, unknown_programs=sorted(registered.keys()-programs.keys()),
                unmapped_sources=sorted(sources.keys()-programs.keys()),
                missing_details=[explain(programs, k, missing[k], evidence) for k in sorted(missing)],
                failed_pass_keys=[explain(programs, k, failures[k], evidence) for k in sorted(failures)],
                observed=sorted(observed), missing=sorted(missing), observed_conflicts=sorted(observed & conflicts))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--log', type=Path, action='append', default=[])
    parser.add_argument('--out', type=Path, default=ROOT/'build/shader-audit.json')
    parser.add_argument('--strict', action='store_true', help='also reject unproven and skipped keys')
    parser.add_argument('--vcs', type=Path, help='PC hl2/shaders/fxc, version 6')
    parser.add_argument('--keys', type=Path, help='compact whitelist of verified .inc + VCS keys')
    parser.add_argument('--approved', type=Path, help='registered keys present in matching VCS without known SKIP')
    args = parser.parse_args()
    if (args.strict or args.keys or args.approved) and not args.vcs:
        parser.error('--keys, --approved and --strict require --vcs')
    catalog, approved = {}, []
    result = audit(args.table, args.log, args.vcs, catalog if args.keys else None,
                   approved if args.approved else None)
    if args.approved:
        args.approved.parent.mkdir(parents=True, exist_ok=True)
        args.approved.write_text(json.dumps(approved, separators=(',', ':'))+'\n', encoding='utf8')
    if args.keys:
        args.keys.parent.mkdir(parents=True, exist_ok=True)
        args.keys.write_text(json.dumps(catalog, separators=(',', ':'))+'\n', encoding='utf8')
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(result, indent=2) + '\n', encoding='utf8')
    print(result['summary'], args.out)
    if (result['summary']['invalid'] or result['unknown_programs'] or result['missing']
            or result['observed_conflicts'] or
            (args.strict and (result['summary']['excluded'] or result['unmapped_sources']
                              or any(p['registered'] and
                                     ('vcs' not in p or p['vcs']['not_in_vcs'] or 'vcs_warning' in p)
                                     for p in result['programs'].values())))):
        raise SystemExit(1)
