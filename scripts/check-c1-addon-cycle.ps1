# Check old addon winners across map changes on a disposable ZIP installation.
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference = 'Stop'
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
$perf = [IO.Path]::GetFullPath("$PSScriptRoot/../build/perf")
$out = "$perf/install-$Run"
. "$PSScriptRoot/runtime-files.ps1"
$root = Get-RuntimeFixtureRoot $out
$files = (Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json).files
$sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
$mod = "$root/left4dead2"
$log = "$mod/console.log"
$archive = "$out/cycle-console.log"
$fixture = "$out/cycle-source"
if ((Test-Path -LiteralPath $fixture) -or (Test-Path -LiteralPath $log) -or (Test-Path -LiteralPath $archive)) {
    throw 'Use a fresh installation fixture'
}
[void][IO.Directory]::CreateDirectory("$fixture/addons/workshop")
$packages = @{'workshop/123.vpk'='world-vtf'; 'manual.vpk'='world-material'}
$hashes = @{}
foreach ($name in $packages.Keys) {
    $variant = $packages[$name]
    $source = "$out/$variant/materials/concrete"
    [void][IO.Directory]::CreateDirectory($source)
    & node "$PSScriptRoot/../tests/runtime/addon-texture.cjs" $source $variant
    if ($LASTEXITCODE) { throw 'Failed to generate legacy addon fixture' }
    $vpk = & "$PSScriptRoot/../tests/runtime/new-fixture-vpk.ps1" -Name "$Run-$variant" -Source "$out/$variant"
    $hashes[$name] = $vpk.SHA256
    [IO.File]::Copy($vpk.Path, "$fixture/addons/$name")
    if ((Get-FileHash -LiteralPath "$fixture/addons/$name").Hash -ne $hashes[$name]) { throw "Stale $name" }
}
$list = "$fixture/addonlist.txt"
$both = '"AddonList" { "workshop\123.vpk" "1" "manual.vpk" "1" }'
$actions = [ordered]@{
    REVERSE = '"AddonList" { "manual.vpk" "1" "workshop\123.vpk" "1" }'
    DISABLE = '"AddonList" { "manual.vpk" "0" "workshop\123.vpk" "0" }'
    RESTORE = $both
}
[IO.File]::WriteAllText($list, $both)
$scenario = @('Test_Wait 6','Test_SendKey \r','Test_Wait 3')
foreach ($step in 'INITIAL','REVERSE','RETURN','DISABLE','RESTORE') {
    if ($step -eq 'RETURN') {
        $scenario += 'echo CYCLE_HOTEL','changelevel c1m1_hotel','Test_WaitForCheckPoint FinishedMapLoad',
                     'Test_Wait 4','sv_cheats 1','unpause','Test_Wait 3','changelevel c1m2_streets'
    } else {
        if ($step -ne 'INITIAL') {
            $scenario += 'disconnect','Test_Wait 3',"echo CYCLE_REQUEST_$step",'Test_Wait 3',
                         'update_addon_paths','mission_reload','Test_Wait 2'
        }
        $scenario += 'map c1m2_streets coop'
    }
    $scenario += 'Test_WaitForCheckPoint FinishedMapLoad','Test_Wait 4','sv_cheats 1','unpause','Test_Wait 3',
                 'director_stop','sb_stop 1','god 1','noclip','Test_Wait 1','setpos_exact 2300 4760 464',
                 'setang_exact 37 115 0','Test_Wait 2',"echo CYCLE_BEGIN_$step",'show_addon_load_order',
                 'mat_reloadmaterial concrete/concrete_floor_02','Test_RunFrame','Test_Wait 2',
                 'getpos',"jpeg cycle_$step 95",'Test_Wait 1',"echo CYCLE_END_$step"
}
$scenario += 'disconnect','Test_Wait 1','echo CYCLE_COMPLETE','quit'
[IO.File]::WriteAllLines("$mod/testscripts/addon_cycle.txt", [string[]]$scenario)
$cmd = "-game left4dead2 -readonlyaddons `"$fixture`" -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript addon_cycle.txt -condebug -perfbackground -dx11stats -tracevpk materials\concrete\concrete_floor_02.vtf +sv_lan 1"
$p = Start-Process "$root/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $out -ArgumentList $cmd -PassThru -RedirectStandardOutput "$out/cycle.log" -RedirectStandardError "$out/cycle.err"
try {
    $null = $p.Handle
    $timer = [Diagnostics.Stopwatch]::StartNew()
    foreach ($step in $actions.Keys) {
        while (!(Test-Path -LiteralPath $log) -or !(Select-String -LiteralPath $log -Pattern "^CYCLE_REQUEST_$step" -Quiet)) {
            if ($timer.Elapsed.TotalSeconds -gt 360 -or $p.WaitForExit(100)) { throw "Missing request $step" }
        }
        # Only the external test driver changes the private fixture list.
        [IO.File]::WriteAllText($list, $actions[$step])
    }
    if (!$p.WaitForExit(120000) -or $p.ExitCode -ne 0) { throw 'Addon cycle client failed' }
    [IO.File]::Move($log, $archive)
    $p.ExitCode | Set-Content -LiteralPath "$out/cycle-exit.txt" -Encoding ascii
    & node "$PSScriptRoot/c1-addon-evidence.cjs" $archive
    if ($LASTEXITCODE -ne 0) { throw 'Unexpected addon cycle evidence' }
    foreach ($step in 'INITIAL','REVERSE','RETURN','DISABLE','RESTORE') {
        if (!(Test-Path -LiteralPath "$mod/screenshots/cycle_$step.jpg")) { throw "Missing screenshot $step" }
    }
} finally {
    if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    Assert-RuntimeFiles $root $files $sentinels
    foreach ($name in $packages.Keys) {
        if ((Get-FileHash -LiteralPath "$fixture/addons/$name").Hash -ne $hashes[$name]) { throw "Changed VPK $name" }
    }
}
if ([IO.File]::ReadAllText($list) -cne $both -or @(Get-ChildItem -LiteralPath $fixture -File -Recurse).Count -ne 3) {
    throw 'Fixture list or source inventory changed'
}
