"""Capture one isolated Windows game session. No injection or global keyboard hooks."""
import argparse
import collections
import ctypes
import hashlib
import json
from pathlib import Path
import re
import shutil
import subprocess as sp
import sys
import time
import uuid

from play_policy import AFTER, BEFORE, SLOW, SPIKE, SUSTAINED

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / 'build/tools'
PM = TOOLS / 'PresentMon.exe'
TRACY = TOOLS / 'tracy/tracy-capture.exe'
EXPORT = TOOLS / 'tracy/tracy-csvexport.exe'
PROFILES = ROOT / 'build/profiles'
HIDDEN = getattr(sp, 'CREATE_NO_WINDOW', 0)


class SlowWindows:
    """Keep complete raw events around spikes, with bounded RAM and output."""
    def __init__(self, output, frequency, memory=32 << 20, budget=128 << 20):
        self.output = output
        self.hz = frequency
        self.memory, self.budget = memory, budget
        self.ring = collections.deque()
        self.windows = []
        self.size = self.evicted = self.truncated = self.streak = 0
        self.until = -1
        self.clock = 0
        self.first_play = None
        self.stream = None

    def write(self, line):
        if len(line) > self.budget:
            self.truncated += 1
            self.budget = 0
            return
        self.stream.write(line)
        self.budget -= len(line)

    def accept(self, line):
        if b' event_qpc=' not in line:
            return
        self.clock = max(self.clock, int(line.rsplit(b' event_qpc=', 1)[1]))
        t = self.clock
        while self.ring and self.ring[0][0] < t-BEFORE*self.hz:
            self.size -= len(self.ring.popleft()[1])
        trigger = False
        if line.startswith(b'PERF_PLAY '):
            row = dict(f.split(b'=', 1) for f in line.split()[1:] if b'=' in f)
            active = all(row.get(k) == v for k, v in (
                (b'active', b'1'), (b'focus', b'1'), (b'paused', b'0'),
                (b'loading', b'0'), (b'menu', b'0')))
            ms = float(row[b'frame_ms'])
            if active and self.first_play is None:
                self.first_play = t
            self.streak = self.streak + 1 if active and ms >= SLOW else 0
            trigger = active and (ms >= SPIKE or self.streak >= SUSTAINED)
        if trigger:
            if t - BEFORE*self.hz > self.until or not self.windows:
                if self.stream:
                    self.stream.close()
                name = f'window-{len(self.windows):04}.log'
                self.stream = (self.output / name).open('xb')
                self.windows.append(dict(file=name, trigger=t, first=t, last=t))
            self.until = t + AFTER*self.hz
            while self.ring:
                when, raw = self.ring.popleft()
                self.windows[-1]['first'] = min(self.windows[-1]['first'], when)
                self.write(raw)
            self.size = 0
        if t <= self.until:
            self.write(line)
            self.windows[-1]['last'] = t
        else:
            self.ring.append((t, line))
            self.size += len(line)
            while self.ring and self.size > self.memory:
                _, raw = self.ring.popleft()
                self.evicted += 1
                self.size -= len(raw)

    def finish(self):
        if self.stream:
            self.stream.close()
        return dict(windows=self.windows, memory_evictions=self.evicted,
                    disk_drops=self.truncated)


def read_events(stream, state, windows, limit=8192):
    for _ in range(limit):
        pos = stream.tell()
        line = stream.readline()
        if not line.endswith(b'\n'):
            stream.seek(pos)
            return False
        if line.startswith(b'PERF_PLAY_MODE '):
            state['capabilities'] = line.decode().strip()
        elif line.startswith(b'PERF_END_SESSION '):
            state['footer'] = line.decode().strip()
            return True
        windows.accept(line)
    return False


def check_stage(stage, deep, out):
    profile = 'diagnostics' if deep else 'performance'
    sp.run(['node', ROOT/'scripts/check-runtime-layout.cjs', profile, '--ready'],
           check=True, creationflags=HIDDEN)
    files = json.loads((stage.parent/'runtime-layout.json').read_text())['files']
    expected = {x['path'].replace('bin64/', 'bin/'): x['sha256'] for x in files}
    for name in ('left4dead2.exe', 'bin/engine.dll', 'bin/tier0.dll', 'bin/launcher.dll',
                 'bin/shaderapidx11.dll', 'bin/materialsystem.dll',
                 'left4dead2/bin/client.dll', 'left4dead2/bin/server.dll'):
        if hashlib.sha256((stage/name).read_bytes()).hexdigest() != expected[name]:
            raise RuntimeError('Rebuild game_runtime: ' + name)
    if not PM.is_file() or not (stage/'left4dead2/pak01_dir.vpk').is_file():
        raise RuntimeError('Need PresentMon and an isolated stage with game content')
    if deep:
        if not all(p.is_file() for p in (TRACY, EXPORT)) or 'bin/client_tracy.dll' not in expected:
            raise RuntimeError('Deep capture needs Tracy tools and --client_trace=y --simulation_trace=y')
        if hashlib.sha256((stage/'bin/client_tracy.dll').read_bytes()).hexdigest() != expected['bin/client_tracy.dll']:
            raise RuntimeError('Mismatched Tracy runtime')
        sp.run(['pwsh', '-NoProfile', '-File', ROOT/'scripts/check-perf-symbols.ps1',
                '-Directory', stage.parent, '-Modules', 'engine,client,server,materialsystem,shaderapidx11',
                '-Csv', out/'symbols.csv'], check=True, creationflags=HIDDEN)
    return expected


def options(mode, width, height):
    args = ['-game', 'left4dead2', '-localbaseline', '-novid', '-windowed', '-noborder',
            '-w', str(width), '-h', str(height), '+fps_max', '300']
    if mode != 'off':
        args += ['-perfmonitor', '-perfplay']
    if mode == 'deep':
        args.append('-perftrace')
    return args


def finish_tracy(proc, out, state):
    # The capture tool has its own hidden console. Send SIGINT only there,
    # so capture can serialize the trace while the game continues running.
    if proc.poll() is None:
        code = ('import ctypes,sys;k=ctypes.windll.kernel32;k.FreeConsole();'
                'sys.exit(0 if k.AttachConsole(int(sys.argv[1])) and '
                'k.SetConsoleCtrlHandler(None,True) and k.GenerateConsoleCtrlEvent(0,0) else 1)')
        state['tracySignalExit'] = sp.run(
            [sys.executable, '-c', code, str(proc.pid)], creationflags=HIDDEN).returncode
    try:
        state['tracyExit'] = proc.wait(25)
    except sp.TimeoutExpired:
        proc.terminate()
        state['tracyExit'] = proc.wait()
    if (out/'capture.tracy').is_file() and state['tracyExit'] == 0:
        for flag, name in [('-m', 'markers'), ('-u', 'zones')]:
            with (out/(name+'.csv')).open('wb') as csv:
                state[name+'Exit'] = sp.run([EXPORT, flag, out/'capture.tracy'],
                                           stdout=csv, creationflags=HIDDEN).returncode


def capture(args, out):
    deep = args.mode == 'deep'
    hz = ctypes.c_longlong()
    ctypes.windll.kernel32.QueryPerformanceFrequency(ctypes.byref(hz))
    state = dict(mode=args.mode, width=args.width, height=args.height, frequency=hz.value,
                 duration=args.seconds, symbols=deep, session='play_'+uuid.uuid4().hex[:12])
    profile = 'diagnostics' if deep else 'performance'
    stage = (PROFILES/profile/'windows/x64/release/game').resolve()
    if not stage.is_relative_to(ROOT/'build'):
        raise RuntimeError('Use the isolated build directory')
    state['modules'] = check_stage(stage, deep, out)
    if sp.run(['pwsh', '-NoProfile', '-Command',
               'if(Get-Process left4dead2,left4dead2_x64 -ErrorAction Ignore){exit 1}'],
              creationflags=HIDDEN).returncode:
        raise RuntimeError('A game is already running')
    if shutil.disk_usage(out).free < (4 << 30):
        raise RuntimeError('Need at least 4 GiB free for capture')
    cmd = [stage/'left4dead2.exe', *options(args.mode, args.width, args.height)]
    fixture = None
    if args.verify:
        fixture = stage/'left4dead2/testscripts'/(state['session']+'.txt')
        fixture.parent.mkdir(exist_ok=True)
        with fixture.open('xb') as target:
            target.write((ROOT/'tests/runtime/play_trace.txt').read_bytes())
        cmd += ['+sv_lan', '1', '-testscript', fixture.name]
    if args.map:
        cmd += ['+sv_lan', '1', '+map', args.map, 'coop']
    state['command'] = sp.list2cmdline(cmd)
    def save():
        (out/'run.json').write_text(json.dumps(state, indent=2), encoding='utf8')
    print('Evidence:', out, flush=True)
    pm = game = tracy = stream = None
    windows = SlowWindows(out, hz.value)
    started = time.monotonic()
    # Give the user time to choose a campaign. The absolute cap also bounds
    # the lifetime of the external collectors if no map ever loads.
    grace = 0 if args.verify or args.mode == 'off' else 300
    timeout = args.seconds + grace
    deadline = started + timeout
    try:
        if deep:
            si = sp.STARTUPINFO()
            si.dwFlags |= sp.STARTF_USESHOWWINDOW
            si.wShowWindow = sp.SW_HIDE
            with (out/'tracy.log').open('wb') as log:
                tracy = sp.Popen([TRACY, '-a', '127.0.0.1', '-o', out/'capture.tracy',
                                  '-s', str(timeout), '-m', '15'], stdout=log,
                                 stderr=sp.STDOUT, startupinfo=si, creationflags=sp.CREATE_NEW_CONSOLE)
        game = sp.Popen(cmd, cwd=stage, creationflags=sp.CREATE_NEW_PROCESS_GROUP)
        state['pid'] = game.pid
        path = stage / f'perf_events_{game.pid}.log'
        flag = stage / f'perf_stop_{game.pid}.flag'
        save()
        with (out/'pm.err').open('wb') as err:
            pm = sp.Popen([PM, '--process_id', str(game.pid), '--session_name', state['session'],
                           '--qpc_time', '--no_console_stats', '--terminate_on_proc_exit',
                           '--timed', str(timeout+10), '--terminate_after_timed',
                           '--output_file', out/'frames.csv'], stdout=err, stderr=sp.STDOUT,
                          creationflags=HIDDEN)
        while game.poll() is None:
            elapsed = time.monotonic() - started
            if time.monotonic() >= deadline or (out/'stop').exists():
                break
            if pm.poll() is not None:
                raise RuntimeError('PresentMon stopped early, see pm.err')
            if args.mode != 'off':
                if not stream and path.exists():
                    stream = path.open('rb')
                if stream and read_events(stream, state, windows):
                    break
                if windows.first_play is not None and 'firstPlayQpc' not in state:
                    state['firstPlayQpc'] = windows.first_play
                    deadline = min(deadline, time.monotonic() + args.seconds)
                    save()
                    print('Gameplay detected. Capture timer started.', flush=True)
                if elapsed > 45 and 'capabilities' not in state:
                    raise RuntimeError('No PERF_PLAY_MODE handshake, rebuild the isolated game')
                if 'capabilities' in state and not state.get('ready'):
                    expected = f'deep={int(deep)} tracy={int(deep)}'
                    if expected not in state['capabilities']:
                        raise RuntimeError('Mismatched diagnostic modes, rebuild game_runtime')
                    state['ready'] = True
                    save()
                    print(state['capabilities'], flush=True)
            time.sleep(.15)
    except KeyboardInterrupt:
        state['interrupted'] = True
    finally:
        if fixture:
            fixture.unlink(missing_ok=True)
        if game:
            if game.poll() is None and args.mode != 'off' and 'footer' not in state:
                flag.touch()
            state['gameExit'] = game.poll()
            state['elapsed'] = time.monotonic()-started
        if pm:
            if pm.poll() is None:
                sp.run([PM, '--session_name', state['session'], '--terminate_existing_session'],
                       stdout=sp.DEVNULL, stderr=sp.DEVNULL, creationflags=HIDDEN)
            state['pmExit'] = pm.wait(20)
            messages = (out/'pm.err').read_text(errors='replace').replace('\0', '')
            state['loss'] = sum(int(x.replace(',', '')) for x in re.findall(
                r'([\d,]+)\s+(?:ETW\s+)?(?:events?|buffers?)\s+(?:were |was )?lost', messages, re.I))
        if tracy:
            finish_tracy(tracy, out, state)
        if game and args.mode != 'off' and path.exists():
            stream = stream or path.open('rb')
            with stream:
                deadline = time.monotonic()+10
                while 'footer' not in state and time.monotonic() < deadline:
                    before = stream.tell()
                    read_events(stream, state, windows)
                    if before == stream.tell():
                        if game.poll() is not None:
                            break
                        time.sleep(.05)
            if 'footer' in state or game.poll() is not None:
                shutil.move(path, out/'events.log')
                flag.unlink(missing_ok=True)
            else:
                shutil.copyfile(path, out/'events.log')
                state['incomplete'] = True
        state['buffer'] = windows.finish()
        save()
    if args.verify and game.poll() is None and 'footer' in state:
        state['gameExit'] = game.wait(timeout=15)
        save()
    if args.mode != 'off':
        sp.run([sys.executable, '-B', ROOT/'scripts/play_review.py', out], check=True)
        if 'footer' not in state or 'capabilities' not in state:
            raise RuntimeError('Incomplete trace, check run.json')
        if deep and (state.get('zonesExit') != 0 or state.get('markersExit') != 0):
            raise RuntimeError('Missing Tracy exports, see tracy.log')
        if args.verify:
            summary = json.loads((out/'summary.json').read_text(encoding='utf8'))
            modes = {s['flashlight'] for s in summary['segments']}
            if (state['gameExit'] != 0 or state['pmExit'] or state['loss']
                    or not state['footer'].endswith(' dropped=0')
                    or not {0, 1}.issubset(modes) or not summary['present']['count']
                    or not summary['gpu_status'].get('ok') or (deep and not summary['tracy'])):
                raise RuntimeError('Incomplete interactive fixture, see summary.json')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--mode', choices=['light', 'deep', 'off'], default='light')
    parser.add_argument('--seconds', type=int)
    parser.add_argument('--width', type=int, default=2560)
    parser.add_argument('--height', type=int, default=1440)
    scene = parser.add_mutually_exclusive_group()
    scene.add_argument('--map', type=lambda x: x if re.fullmatch(r'c\d+m\d+_[a-z0-9_]+', x) else parser.error('Expected campaign map'))
    scene.add_argument('--verify', action='store_true', help='Run the isolated street fixture and quit')
    parser.add_argument('--output', type=Path)
    parser.add_argument('--stop', type=Path, metavar='SESSION')
    args = parser.parse_args()
    if args.stop:
        if not (args.stop/'run.json').is_file():
            parser.error('Expected capture directory')
        (args.stop/'stop').touch()
        return
    if args.seconds is None:
        args.seconds = 60 if args.mode == 'deep' else 1800
    if not 1 <= args.seconds <= (300 if args.mode == 'deep' else 3600):
        parser.error('Capture length out of range')
    out = (args.output or ROOT/'build/perf'/time.strftime('play-%Y%m%d-%H%M%S')).resolve()
    out.mkdir(parents=True)
    capture(args, out)


if __name__ == '__main__':
    main()
