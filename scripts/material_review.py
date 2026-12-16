"""Review material_exec diagnostics against mounted inputs and recorded draws."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path

from material_exec import classify
from shader_audit import TABLE
from shader_pack import ROW
from shader_scan import material


def source_references(inventory, issues):
    """Index selected model texture paths, VMT dependencies and actual map overrides."""
    rows = {name: dict(issue, referenced_by=[], models=[], vmt_users=[], draws=[])
            for name, issue in issues.items()}
    global_materials = inventory['materials']
    # Inventory input hashes identify the selected mount, not whether it is
    # loose or packaged. Keep local overrides scoped to their owning BSP.
    for source, digest in inventory['inputs'].items():
        if not source.endswith('.vmt'):
            continue
        owner, sep, local = source.partition('!')
        key = owner + ':' + material(local) if sep else material(source.partition('/')[2])
        if key in rows:
            rows[key].update(source=source, sha256=digest)
    for name in rows:
        scope, _, path = name.rpartition(':')
        group = inventory['maps'][scope]['overrides'] if scope else global_materials
        if group[path]['shader'] != rows[name]['shader']:
            raise ValueError('inventory and selector results disagree for ' + name)

    def lookup(path, scope, local):
        return scope + ':' + path if path in local else path

    def collect(scope, local, models):
        for path, entry in local.items():
            refs = set(entry.get('includes', []))
            if entry['shader'] == 'subrect':
                refs.add(material(entry['params'].get('$material', '')))
            for ref in refs:
                key = lookup(ref, scope, local) if scope else ref
                if key in rows:
                    rows[key]['vmt_users'].append(scope + ':' + path if scope else path)
        for model, header in models.items():
            for tex in set(header['textures']):
                for folder in header['paths'] or ['']:
                    candidate = material(folder + '/' + tex)
                    if candidate in local or candidate in global_materials:
                        key = lookup(candidate, scope, local) if scope else candidate
                        if key in rows:
                            rows[key]['models'].append(scope + ':' + model if scope else model)
                        break

    collect('', global_materials, inventory['models'])
    for scope, scene in inventory['maps'].items():
        local = scene['overrides']
        collect(scope, local, scene['local_models'])
        for path in scene['materials']:
            key = lookup(path, scope, local)
            if key in rows:
                rows[key]['referenced_by'].append(scope)
    for row in rows.values():
        for field in ('referenced_by', 'models', 'vmt_users'):
            row[field] = sorted(set(row[field]))
    return rows


def check_stage(stage, raw, vcs, registered):
    name, fixed, dynamic = raw
    # Source uses -1 for the default VS dynamic index.
    if not isinstance(name, str) or not name or type(fixed) is not int or type(dynamic) is not int:
        raise ValueError('invalid shader key')
    if stage == 'vs' and dynamic == -1:
        dynamic = 0
    key = (name.lower(), fixed, dynamic)
    state = classify(key, vcs)
    alias = vcs.get(key[0], {}).get('aliases', {}).get(str(fixed))
    symbol = registered.get((stage, *key))
    result = dict(key=key, vcs=state, symbol=symbol)
    if alias is not None:
        target = registered.get((stage, key[0], int(alias), dynamic))
        result.update(alias=int(alias), target_symbol=target,
                      same_symbol=bool(target and symbol == target))
    return result


def review(inventory, modeled, vcs, table, traces):
    rows = source_references(inventory, modeled['source_issues'])
    records = ROW.findall(table.read_text('ascii'))
    registered = {('vs' if vertex == 'true' else 'ps', name, int(fixed), int(dynamic)): symbol
                  for vertex, name, fixed, dynamic, symbol, _ in records}
    if not records or len(registered) != len(records):
        raise ValueError('empty or duplicate SM5 registrations')
    by_path = defaultdict(set)
    for path in inventory['materials']:
        by_path[path].add(path)
    for scope, scene in inventory['maps'].items():
        for path in scene['overrides']:
            by_path[path].add(scope + ':' + path)

    summary, files = Counter(dx9_draws=0, dx11_draws=0, dx9_missing=0,
                             dx9_unverified=0, ambiguous_scope=0), {}
    for trace in traces:
        count = 0
        with trace.open(encoding='utf8') as stream:
            for count, line in enumerate(stream, 1):
                draw = json.loads(line)
                if draw['version'] != 1 or draw['api'] not in ('dx9', 'dx11'):
                    raise ValueError(f'unsupported trace {trace}:{count}')
                path = material(draw['material'])
                matches = by_path.get(path, set())
                if not any(key in rows for key in matches):
                    continue
                if len(matches) != 1:
                    # v1 draws have no BSP identity. Do not attribute a map-local
                    # draw to another map or a shadowed global VMT.
                    summary['ambiguous_scope'] += 1
                    continue
                key, = matches
                stages = {stage: check_stage(stage, draw[stage], vcs, registered)
                          for stage in ('vs', 'ps')}
                rows[key]['draws'].append(dict(trace=str(trace), line=count, api=draw['api'],
                                               frame=draw['frame'], draw=draw['draw'], **stages))
                summary[draw['api'] + '_draws'] += 1
                if draw['api'] == 'dx9':
                    if any(s['vcs'] != 'present' for s in stages.values()):
                        summary['dx9_unverified'] += 1
                    if any(s['vcs'] == 'present' and not s['symbol'] for s in stages.values()):
                        summary['dx9_missing'] += 1
        if not count:
            raise ValueError('empty trace ' + str(trace))
        files[str(trace)] = count
    summary.update(issues=len(rows), map_referenced=sum(bool(r['referenced_by']) for r in rows.values()),
                   captured=sum(bool(r['draws']) for r in rows.values()))
    return dict(summary=summary, files=files, source_issues=rows)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('inventory', 'modeled', 'vcs', 'out'):
        parser.add_argument('--' + name, type=Path, required=True)
    parser.add_argument('--table', type=Path, default=TABLE)
    parser.add_argument('--trace', type=Path, action='append', required=True)
    args = parser.parse_args()
    report = review(*(json.loads(p.read_text('utf8')) for p in (args.inventory, args.modeled, args.vcs)),
                    args.table, args.trace)
    args.out.write_text(json.dumps(report, indent=2, ensure_ascii=False) + '\n', 'utf8')
    print(json.dumps(report['summary']))
    if report['summary']['dx9_missing']:
        raise SystemExit(1)


if __name__ == '__main__':
    main()
