# Exercise menu-only refresh commands on a disposable ZIP installation.
param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run, [switch]$Extended)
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
$fixture = "$out/refresh-source"
if ((Test-Path -LiteralPath $fixture) -or (Test-Path -LiteralPath $log)) { throw 'Use a fresh installation fixture' }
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
    PARTIAL = '"AddonList" { "manual.vpk" "1"'
    MISSING = $null
    REVERSE = '"AddonList" { "manual.vpk" "1" "workshop\123.vpk" "1" }'
    DISABLE = '"AddonList" { "manual.vpk" "0" "workshop\123.vpk" "0" }'
    RESTORE = $both
}
if ($Extended) {
    $actions.Insert(2, 'BUSY', '"AddonList" {}')
    $actions.Insert(3, 'DIRECTIVE', '#include "missing.txt" "AddonList" {}')
    $actions.Insert(4, 'OVERSIZE', '"AddonList" {}'.PadRight(4MB + 1))
}
[IO.File]::WriteAllText($list, $both)
$scenario = @('Test_Wait 6','Test_SendKey \r','Test_Wait 3')
foreach ($step in @('INITIAL') + @($actions.Keys) + @('UNLOAD')) {
    if ($step -eq 'UNLOAD') { $scenario += 'unload_all_addons' }
    elseif ($step -ne 'INITIAL') {
        $scenario += "echo REFRESH_REQUEST_$step",'Test_Wait 3','update_addon_paths'
    }
    $scenario += "echo ORDER_BEGIN_$step",'show_addon_load_order','show_addon_metadata',"echo ORDER_END_$step"
}
$scenario += 'Test_Wait 1','quit'
[IO.File]::WriteAllLines("$mod/testscripts/addon_refresh.txt", [string[]]$scenario)
$cmd = "-game left4dead2 -readonlyaddons `"$fixture`" -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript addon_refresh.txt -condebug -perfbackground +sv_lan 1"
$writer = $null
$p = Start-Process "$root/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $out -ArgumentList $cmd -PassThru -RedirectStandardOutput "$out/refresh.log" -RedirectStandardError "$out/refresh.err"
try {
    $null = $p.Handle
    $timer = [Diagnostics.Stopwatch]::StartNew()
    foreach ($step in $actions.Keys) {
        while (!(Test-Path -LiteralPath $log) -or !(Select-String -LiteralPath $log -Pattern "^REFRESH_REQUEST_$step" -Quiet)) {
            if ($timer.Elapsed.TotalSeconds -gt 150 -or $p.WaitForExit(100)) { throw "Missing request $step" }
        }
        # Only the external test driver changes the private fixture list.
        if ($writer) { $writer.Dispose(); $writer = $null }
        if ($step -eq 'MISSING') { [IO.File]::Move($list, "$out/partial-list.txt") }
        else { [IO.File]::WriteAllText($list, $actions[$step]) }
        if ($step -eq 'BUSY') { $writer = [IO.File]::Open($list, 'Open', 'ReadWrite', 'Read') }
    }
    if (!$p.WaitForExit(60000) -or $p.ExitCode -ne 0) { throw 'Refresh client failed' }
    $text = Get-Content -LiteralPath $log -Raw
    $deferred = if ($Extended) { 5 } else { 2 }
    if ([regex]::Matches($text, 'refresh deferred, retained=2').Count -ne $deferred) { throw 'Missing retention diagnostics' }
    foreach ($step in @('INITIAL') + @($actions.Keys) + @('UNLOAD')) {
        $block = [regex]::Match($text, "(?ms)^ORDER_BEGIN_$step\s*(.*?)^ORDER_END_$step")
        if (!$block.Success) { throw "Missing order $step" }
        $matchesInOrder = [regex]::Matches($block.Groups[1].Value, '(?im)^[^\r\n]*?[/\\](123|manual)\.vpk\s*$')
        $order = @($matchesInOrder | ForEach-Object { $_.Groups[1].Value }) -join ','
        $expected = if ($step -in 'DISABLE','UNLOAD') { '' } elseif ($step -eq 'REVERSE') { 'manual,123' } else { '123,manual' }
        if ($order -ne $expected) { throw "Unexpected order in $step [$order], expected [$expected]" }
        $metadata = [regex]::Matches($block.Groups[1].Value, '(?im)^CONTENT: .*[/\\](123|manual)\.vpk\)').Count
        if ($metadata -ne $matchesInOrder.Count) { throw "Incorrect metadata count in $step" }
        Write-Output "$step [$order] metadata=$metadata"
    }
} finally {
    if ($writer) { $writer.Dispose() }
    if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    Assert-RuntimeFiles $root $files $sentinels
    foreach ($name in $packages.Keys) {
        if ((Get-FileHash -LiteralPath "$fixture/addons/$name").Hash -ne $hashes[$name]) { throw "Changed VPK $name" }
    }
}
if ([IO.File]::ReadAllText($list) -cne $both -or @(Get-ChildItem -LiteralPath $fixture -File -Recurse).Count -ne 3) {
    throw 'Fixture list or source inventory changed'
}
