param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run)
$ErrorActionPreference = 'Stop'
if (![Environment]::Is64BitProcess) { throw 'Use x64 PowerShell' }
if (Get-Process left4dead2 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
$out = [IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
$root = "$out\Game Root"
$mod = "$root\left4dead2"
$files = (Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json).files
$sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
. "$PSScriptRoot/runtime-files.ps1"
Assert-RuntimeFiles $root $files $sentinels
$expected = @{}
foreach ($file in $files) {
    $path = [IO.Path]::GetFullPath("$root/$($file.path)")
    $expected.Add([IO.Path]::GetFileName($path), $path)
}
foreach ($name in 'dxgi.dll','d3d11.dll') { $expected.Add($name, [IO.Path]::Combine([Environment]::SystemDirectory, $name)) }
[IO.File]::Copy("$PSScriptRoot/../tests/runtime/pbr_world.txt", "$mod/testscripts/pbr_world.txt")
$seen = @{}
$command = '-game left4dead2 -localbaseline -insecure -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript pbr_world.txt -condebug -perfbackground -dx11stats -dx11quality 3 +sv_lan 1'
$p = Start-Process "$root/left4dead2.exe" -WindowStyle Hidden -WorkingDirectory $out -ArgumentList $command -PassThru -RedirectStandardOutput "$out/game.log" -RedirectStandardError "$out/game.err"
try {
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!$p.WaitForExit(500)) {
        if ($timer.Elapsed.TotalSeconds -gt 210) { throw 'Isolated client timed out.' }
        $p.Refresh()
        try { $modules = $p.Modules } catch { if ($p.HasExited) { break }; throw }
        foreach ($module in $modules) {
            $name = $module.ModuleName
            if (!$expected.ContainsKey($name)) { continue }
            $seen[$name] = $module.FileName
            if ($module.FileName -ne $expected[$name]) { throw "Unexpected module $($module.FileName)" }
        }
    }
    $p.WaitForExit()
    $p.ExitCode | Set-Content "$out/exit.txt"
    if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
    foreach ($name in 'launcher','engine','tier0','vstdlib','steam_api64','filesystem_stdio','shaderapidx11','client','server','matchmaking','dxgi','d3d11') {
        if (!$seen.ContainsKey("$name.dll")) { throw "Did not observe $name.dll" }
    }
    if (!(Select-String -LiteralPath "$mod/console.log" -SimpleMatch 'PBR_WORLD_END' -Quiet)) { throw 'Incomplete map test' }
    foreach ($shot in 'floor','light','reload','close','room') {
        if (!(Test-Path -LiteralPath "$mod/screenshots/pbr_world_$shot.jpg")) { throw "Missing $shot screenshot" }
    }
    Write-Output "Verified $($seen.Count) loaded modules and 5 screenshots."
} finally {
    if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
    $seen | ConvertTo-Json | Set-Content "$out/modules.json" -Encoding UTF8
    Assert-RuntimeFiles $root $files $sentinels
}
