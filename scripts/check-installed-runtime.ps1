param([Parameter(Mandatory)][ValidatePattern('^[a-z0-9][a-z0-9-]{0,39}$')][string]$Run, [switch]$Persistence)
$ErrorActionPreference = 'Stop'
if (![Environment]::Is64BitProcess) { throw 'Use x64 PowerShell' }
if (Get-Process left4dead2,left4dead2_x64 -ErrorAction SilentlyContinue) { throw 'A game client is already running.' }
$out = [IO.Path]::GetFullPath("$PSScriptRoot/../build/perf/install-$Run")
. "$PSScriptRoot/runtime-files.ps1"
$root = Get-RuntimeFixtureRoot $out
$mod = "$root\left4dead2"
$files = (Get-Content -Raw -LiteralPath "$out/install.json" | ConvertFrom-Json).files
$sentinels = Get-Content -Raw -LiteralPath "$out/sentinels.json" | ConvertFrom-Json
Assert-RuntimeFiles $root $files $sentinels
$expected = @{}
foreach ($file in $files) {
    if ($file.path -ceq 'bin64/shaders/dx11_sm5.bin') { continue }
    $path = [IO.Path]::GetFullPath("$root/$($file.path)")
    $expected.Add([IO.Path]::GetFileName($path), $path)
}
foreach ($name in 'dxgi.dll','d3d11.dll') { $expected.Add($name, [IO.Path]::Combine([Environment]::SystemDirectory, $name)) }
function Invoke-InstalledMap([string]$Scenario, [string]$Prefix) {
    $seen = @{}
    $command = "-localbaseline -windowed -noborder -w 1280 -h 720 -novid -nojoy -nobreakpad -testscript $Scenario.txt -condebug -perfbackground -dx11stats +sv_lan 1"
    $p = Start-Process "$root/left4dead2_x64.exe" -WindowStyle Hidden -WorkingDirectory $out -ArgumentList $command -PassThru -RedirectStandardOutput "$out/${Prefix}game.log" -RedirectStandardError "$out/${Prefix}game.err"
    try {
        # Windows PowerShell 5 loses ExitCode after redirected processes exit
        # unless the native process handle was opened while still running.
        $null = $p.Handle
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
        if (Select-String -LiteralPath "$mod/console.log" -SimpleMatch X86_CONFIG_EXECUTED -Quiet) { throw "Loaded x86 settings" }
        if ($Persistence -and !(Select-String -LiteralPath "$mod/console.log" -SimpleMatch X64_AUTOEXEC_PASS -Quiet)) { throw "Missing x64 autoexec" }
        if ($null -eq $p.ExitCode) { throw 'Client exit code unavailable' }
        $p.ExitCode | Set-Content "$out/${Prefix}exit.txt"
        if ($p.ExitCode -ne 0) { throw "Client exit $($p.ExitCode)" }
        foreach ($name in 'launcher','engine','tier0','vstdlib','steam_api64','filesystem_stdio','shaderapidx11','client','server','matchmaking','dxgi','d3d11') {
            if (!$seen.ContainsKey("$name.dll")) { throw "Did not observe $name.dll" }
        }
        Write-Output "Verified $($seen.Count) loaded modules in $Scenario."
    } finally {
        if (!$p.HasExited) { $p.Kill(); $p.WaitForExit() }
        $seen | ConvertTo-Json | Set-Content "$out/${Prefix}modules.json" -Encoding UTF8
        Assert-RuntimeFiles $root $files $sentinels
    }
}

$source = [IO.File]::ReadAllText("$PSScriptRoot/../tests/runtime/installed_world.txt")
if ($Persistence) {
    [IO.File]::WriteAllText("$mod/cfg/autoexec_x64.cfg", "echo X64_AUTOEXEC_PASS`n")
    $ems = "$mod/ems/MyMod/settings.txt"
    if (Test-Path -LiteralPath $ems) { throw 'Use a new installation fixture' }
    [void][IO.Directory]::CreateDirectory("$mod/scripts/vscripts")
    [IO.File]::Copy("$PSScriptRoot/../tests/runtime/installed_ems.nut", "$mod/scripts/vscripts/installed_ems.nut")
    [IO.File]::Copy("$PSScriptRoot/../tests/runtime/installed_restart.txt", "$mod/testscripts/installed_restart.txt")
    [IO.File]::WriteAllText("$mod/ems/exact.txt", ('x' * 16383) + 'Z')
    [IO.File]::WriteAllText("$mod/ems/oversize.txt", ('x' * 16385))
    [IO.File]::WriteAllText("$mod/cfg/installed_persistence.cfg", "echo INSTALLED_CFG_PASS`n")
    $source = $source.Replace('echo INSTALLED_WORLD_END', "script_execute installed_ems`nscript VerifyInstalledEMS(true)`necho INSTALLED_WORLD_END")
}
[IO.File]::WriteAllText("$mod/testscripts/installed_world.txt", $source)
Invoke-InstalledMap 'installed_world' ''
if (!(Select-String -LiteralPath "$mod/console.log" -SimpleMatch 'INSTALLED_WORLD_END' -Quiet)) { throw 'Incomplete map test' }
foreach ($shot in 'floor','light','reload','close','room') {
    if (!(Test-Path -LiteralPath "$mod/screenshots/installed_world_$shot.jpg")) { throw "Missing $shot screenshot" }
}
Write-Output 'Verified 5 screenshots.'
if ($Persistence) {
    if (!(Select-String -LiteralPath "$mod/console.log" -SimpleMatch 'EMS_WRITE_PASS' -Quiet)) { throw 'EMS write test failed' }
    if ([IO.File]::ReadAllText($ems) -cne ('local-settings-v1' + [char]0)) { throw 'Wrong EMS content or write root' }
    foreach ($dir in $out,$root) {
        if (Test-Path -LiteralPath "$dir/ems") { throw "Unexpected EMS directory in $dir" }
    }
    [IO.File]::Move("$mod/console.log", "$out/first-console.log")
    $preserved = @{}
    if (!(Test-Path "$mod/cfg/video_x64.txt")) { throw 'Missing isolated x64 video settings' }
    if (!(Test-Path "$mod/cfg/config_x64.cfg")) { throw "Missing x64 settings" }
    foreach ($path in $ems,"$mod/cfg/installed_persistence.cfg","$mod/cfg/config_x64.cfg","$mod/cfg/autoexec_x64.cfg","$mod/cfg/video_x64.txt","$mod/cfg/videodefaults_x64.txt") {
        if (Test-Path -LiteralPath $path) { $preserved[$path] = (Get-FileHash -LiteralPath $path).Hash }
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = "$out/runtime.zip"
    if ((Get-FileHash -LiteralPath $zip).Hash -ne (Get-Content -LiteralPath "$zip.sha256")) { throw 'ZIP changed' }
    $archive = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        foreach ($file in $files) {
            $entry = $archive.GetEntry($file.path)
            Assert-RuntimeDestination $file.path
            if (!$entry) { throw "Missing upgrade target $($file.path)" }
            [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, "$root/$($file.path)", $true)
        }
    } finally { $archive.Dispose() }
    Assert-RuntimeFiles $root $files $sentinels
    foreach ($path in $preserved.Keys) {
        if ((Get-FileHash -LiteralPath $path).Hash -ne $preserved[$path]) { throw "Upgrade changed $path" }
    }
    Invoke-InstalledMap 'installed_restart' 'restart-'
    foreach ($marker in 'EMS_RESTART_PASS','INSTALLED_CFG_PASS') {
        if (!(Select-String -LiteralPath "$mod/console.log" -SimpleMatch $marker -Quiet)) { throw "Missing $marker" }
    }
    if ((Get-FileHash -LiteralPath $ems).Hash -ne $preserved[$ems]) { throw 'Read-back changed EMS data' }
    Write-Output 'Verified EMS and configuration after ZIP upgrade and process restart.'
}
