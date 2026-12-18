"""Rebuild a capture without a game launch and check diagnostic coverage."""
import argparse
from html import escape
import json
from pathlib import Path
import subprocess
import sys

from perf_trace import analyze


def load(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))


def check(run, summary, report):
    problems = []
    if '-perfchasecheck' in run['Command'].lower().split():
        counts = report['Events']
        if not counts.get('CUT') or counts.get('CUT') != counts.get('CUT_CHECK') or counts.get('CUT_MISMATCH'):
            problems.append('missing or divergent chase paths')
    if (not run.get('Trace') or run.get('Failure') or run['GameExit'] or run['LostEvents']
            or summary['LostFocusPolls'] or summary['EngineFocusLosses'] or not summary['CameraAligned']):
        problems.append('invalid session or camera')
    if run.get('Crowd') and not summary.get('HundredAlive'):
        problems.append('insufficient horde')
    if run.get('CrowdRoute') == 'combat' and not summary.get('Route', {}).get('Shots'):
        problems.append('missing shots')
    if not report['CpuSamples']:
        problems.append('missing host samples')
    if 'shaderapidx9' not in run['Command'].lower():
        n = report['Presents']
        if not n or report['CpuLinked'] != n or report['GpuSamples'] != n:
            problems.append('unlinked frames or incomplete GPU timestamps')
        for key in ('MissingDraw', 'MissingResources', 'MissingApi', 'MissingStages'):
            if report[key]:
                problems.append(key)
        if report['ResourceLedger']['Unmatched']:
            problems.append('unmatched resources')
    if run.get('ClientProbe'):
        for key in ('SIM','CLIENT','VM','INFECTED','MAP'):
            if not report['Events'].get(key):
                problems.append('missing '+key)
    return problems


def review(folder, replay=False):
    run = load(folder/'run.json')
    summary = load(folder/'summary.json')
    if replay:
        with (folder/'events.log').open(encoding='utf8',errors='replace') as source:
            analyze(source, folder, run['Markers']['BEGIN'], run['Markers']['END'],
                    run['Diagnostics']['SlowThresholdMs'], pid=run['ProcessId'])
    report = load(folder/'trace.json')
    problems = check(run, summary, report)
    if run['ClientProbe'] and not problems:
        for name in ('client-probe','queue-audit'):
            if name == 'queue-audit' and not report['Events'].get('MAT_JOB'):
                continue
            subprocess.run([sys.executable,str(Path(__file__).with_name(name+'.py')),str(folder)],check=True)
    status = dict(diagnostic=True, complete=not problems, errors=problems)
    (folder/'coverage.json').write_text(json.dumps(status, indent=2),encoding='utf8')
    doc = ['<!doctype html><meta charset="utf-8"><title>引擎采集报告</title>',
           '<style>body{max-width:960px;margin:30px auto;font:16px/1.6 system-ui;color:#172c42}table{width:100%;border-collapse:collapse}td,th{text-align:right;border-bottom:1px solid #dae3ea;padding:4px}td:first-child,th:first-child{text-align:left}a{color:#006064;margin-right:14px}</style>',
           f'<h1>{escape(run["Map"])} · 引擎采集报告</h1>',
           '<p>诊断采集含额外开销。阶段可能嵌套，不能直接相加。</p>',
           '<strong>'+escape(', '.join(problems) or '覆盖检查通过')+'</strong>',
           f'<p>提交 {report["Presents"]}　主机帧关联 {report["CpuLinked"]}　GPU 有效 {report["GpuSamples"]}　慢帧 {report["SlowFrames"]}</p>']
    for label, file in [('战斗','client-analysis.html'),('慢帧','slowframes.json'),('线程','thread-spans.csv'),
                        ('逐帧','trace-frames.csv'),('资源','resources.csv'),('重复创建','recreated.csv'),
                        ('地图','map-transitions.csv'),('模拟','sim.csv'),('故障','fault.log')]:
        if (folder/file).exists():
            doc.append(f'<a href="{file}">{label}</a>')
    doc.append('<h2>耗时分布 · 毫秒</h2><table><tr><th>指标</th><th>样本</th><th>P50</th><th>P95</th><th>P99</th></tr>')
    for key, values in report['Timing'].items():
        doc.append(f'<tr><td>{escape(key)}</td><td>{values["samples"]}</td>'+
                   ''.join(f'<td>{values[k]:.4f}</td>' for k in ('p50','p95','p99'))+'</tr>')
    doc.append('</table><h2>事件与资源</h2><pre>'+escape(json.dumps(
        dict(events=report['Events'],resources=report['ResourceLedger']),indent=2))+'</pre>')
    (folder/'review.html').write_text(''.join(doc),encoding='utf8')
    if problems:
        raise ValueError(', '.join(problems))


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--replay',action='store_true')
    args = parser.parse_args()
    review(args.folder,args.replay)
