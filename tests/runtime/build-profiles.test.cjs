'use strict';
const {test} = require('node:test');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const path = require('node:path');
const fs = require('node:fs');
const {profileDirectory} = require('../../scripts/check-runtime-layout.cjs');
const cwd = path.resolve(__dirname,'../..');
const shell = cmd => execFileSync('pwsh',['-NoProfile','-NonInteractive','-Command',cmd],
    {cwd, encoding:'utf8', windowsHide:true, stdio:'pipe'});

test('profiles isolate all outputs and spell out every Xmake switch', () => {
    const plans = JSON.parse(shell(". ./scripts/build-profiles.ps1; 'dev','debug','release','performance','diagnostics','tests','tests-debug','play' | ForEach-Object { Get-BuildProfile $_ } | ConvertTo-Json -Depth 5"));
    assert.deepEqual(plans.pop(),plans[0]);
    assert.equal(new Set(plans.map(p=>p.Output)).size,7);
    const options = [...fs.readFileSync(path.join(cwd,'xmake.lua'),'utf8').matchAll(/^option\("(\w+)"\)/gm)].map(m=>m[1]);
    for (const p of plans) {
        assert.equal(path.resolve(cwd,p.Directory),profileDirectory(p.Name));
        for (const name of options) assert.equal(typeof p.Flags[name],'boolean',name);
        assert.equal(p.Flags.client_trace,p.Name==='diagnostics');
        assert.equal(p.Flags.simulation_trace,p.Flags.client_trace);
        assert.equal(p.Flags.perf_symbols,['diagnostics','performance'].includes(p.Name));
        assert.equal(p.Flags.release_ltcg,['release','diagnostics','performance','tests'].includes(p.Name));
        assert.equal(p.Flags.dev_incremental,p.Name==='dev');
        for (const key of ['render_capture','perf_background','bone_probe']) assert.equal(p.Flags[key],false);
    }
});

test('only the complete Release profile may package', () => {
    for (const mode of ['dev','diagnostics','performance','debug','play','tests','release client','release -Run'])
        assert.throws(()=>shell('./build.ps1 '+mode+' -Package'), /Only release/);
    const workflow=fs.readFileSync(path.join(cwd,'.github/workflows/windows-release.yml'),'utf8');
    assert.match(workflow,/run: \.\/build.ps1 release -Package /);
    assert.match(workflow,/tags: \['\*\*', '!assets-\*\*'\]/);
    assert.match(workflow,/-Package -SoundPacks \$env:SOUND_ZIP/);
    assert.doesNotMatch(workflow,/xmake build |package-runtime.ps1/);
});

test('sound pack cache is pinned and cannot install code or overwrite built-in cues', () => {
    shell(`
        $ErrorActionPreference='Stop'
        . ./scripts/runtime-files.ps1
        . ./scripts/soundpacks.ps1
        $pin=Get-SoundPackPin
        $base='left4dead2/sound/reborn/loud/'
        Assert-RuntimeDestination ($base+'HKS_Test/hit1.wav')
        foreach($bad in 'HKS_Test/../hit1.wav','HKS_Test/autoexec.cfg','HKS_Test/hit9.wav',
            'gvhbox/hit1.wav','HKS_A/name.txt:stream','HKS_A/sub/hit1.wav','HKS_A/client.dll'){
            try { Assert-RuntimeSoundPackPath ($base+$bad); throw 'accepted unsafe path' }
            catch { if($_.Exception.Message -notlike 'Unexpected sound pack path:*'){throw} }
        }
        $dir=[IO.Directory]::CreateTempSubdirectory().FullName
        $path=Join-Path $dir $pin.file
        try {
            [IO.File]::WriteAllText($path,'corrupt')
            try { Get-ReleaseSoundPacks $dir; throw 'accepted damaged cache' }
            catch { if($_.Exception.Message -notlike 'Sound pack SHA-256 mismatch:*'){throw} }
        } finally { [IO.File]::Delete($path); [IO.Directory]::Delete($dir) }
    `);
});

test('native multicore defaults follow the game menu without shipping video settings', () => {
    const read = file => fs.readFileSync(path.join(cwd,file),'utf8');
    assert.match(read('src/videocfg/videocfg.cpp'),/SetInt\(\s*"setting.mat_queue_mode",\s*-1\s*\)/);
    assert.match(read('src/materialsystem/cmaterialsystem.cpp'),/ConVar mat_queue_mode\(\s*"mat_queue_mode",\s*"-1"/);
    assert.match(read('src/gameui/l4d360ui/vvideo.cpp'),/QueuedModeEnabled"[^{}]*\{\s*m_iQueuedMode = -1;/);
});

test('deployment rejects an old invocation, omitted flags and a diagnostic override', () => {
    shell(`
        $ErrorActionPreference='Stop'
        . ./scripts/build-profiles.ps1
        $p=Get-BuildProfile release
        $m=@{mode='release'; invocation='new'; flags=@{}+$p.Flags}
        Assert-BuildManifest $p $m new
        foreach ($case in 'old','diagnostic','missing') {
            $m.invocation='new'
            if ($case -eq 'old') { $m.invocation='old' }
            $m.flags.client_trace=$case -eq 'diagnostic'
            if ($case -eq 'missing') { $m.flags.Remove('client_trace') }
            try { Assert-BuildManifest $p $m new; throw 'Accepted stale output' }
            catch { if ($_.Exception.Message -notmatch '^(Unexpected Xmake|Stale runtime)') { throw } }
        }
        exit 0
    `);
});

test('seeding shares only assets and preserves local settings and binaries', () => {
    const {seedProfile} = require('../../scripts/seed-profile.cjs');
    const root=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'reborn-seed-'));
    const src=path.join(root,'src'), dst=path.join(root,'dst');
    try {
        function put(dir,file,value) {
            fs.mkdirSync(path.dirname(path.join(dir,file)),{recursive:true});
            fs.writeFileSync(path.join(dir,file),value);
        }
        for (const file of ['bin/dxsupport.cfg','steam_appid.txt','left4dead2/gameinfo.txt',
            'left4dead2/pak01_dir.vpk','left4dead2/cfg/video.txt','left4dead2/cfg/config.cfg',
            'left4dead2/cfg/config_x64.cfg','left4dead2/cfg/autoexec_x64.cfg','left4dead2/cfg/video_x64.txt',
            'left4dead2/bin/client.dll','left4dead2/addons/bad.vpk']) put(src,file,'source');
        put(dst,'bin/engine.dll','engine');
        put(dst,'left4dead2/bin/client.dll','client');
        put(dst,'left4dead2/cfg/config.cfg','local');
        seedProfile(dst,[src]);
        seedProfile(dst,[src]);
        assert.equal(fs.readFileSync(path.join(dst,'left4dead2/bin/client.dll'),'utf8'),'client');
        assert.equal(fs.readFileSync(path.join(dst,'left4dead2/cfg/config.cfg'),'utf8'),'local');
        assert(!fs.existsSync(path.join(dst,'left4dead2/cfg/video.txt')));
        for (const file of ['config_x64.cfg','autoexec_x64.cfg','video_x64.txt'])
            assert(!fs.existsSync(path.join(dst,'left4dead2/cfg',file)));
        assert(!fs.existsSync(path.join(dst,'left4dead2/addons/bad.vpk')));
        assert.equal(fs.statSync(path.join(dst,'left4dead2/pak01_dir.vpk')).nlink,2);
        assert.equal(fs.statSync(path.join(dst,'left4dead2/gameinfo.txt')).nlink,1);
    } finally {
        fs.rmSync(root,{recursive:true,force:true});
    }
});

test('capture and packaging require a verified receipt for this exact profile and build', () => {
    const {checkReceipt} = require('../../scripts/check-runtime-layout.cjs');
    const manifest = {invocation:'new'};
    const receipt = {state:'verified',profile:'release',invocation:'new'};
    checkReceipt(manifest,receipt,'release');
    for (const change of [{invocation:'old'},{profile:'dev'},{state:'building'}])
        assert.throws(()=>checkReceipt(manifest,{...receipt,...change},'release'),/Incomplete/);
});
